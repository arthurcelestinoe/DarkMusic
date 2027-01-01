// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// Storage and caching tests: in-memory SQLite, fake resolver, no network.

#include "core/CachingStreamResolver.h"
#include "storage/Database.h"
#include "storage/SqliteKeyValueStore.h"
#include "storage/SqliteLibrary.h"
#include "storage/SqliteStreamCache.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QTimeZone>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace DarkMusic;
using namespace DarkMusic::Storage;

namespace
{

Track track(const QString &id)
{
    Track t;
    t.videoId = id;
    t.title = u"Title "_s + id;
    t.artists = {u"Artist A"_s, u"Artist B"_s};
    t.album = u"Album"_s;
    t.durationSeconds = 200;
    t.thumbnail = QUrl(u"https://img/"_s + id);
    return t;
}

//! "a b c": the tracks' ids in order.
QString ids(const TrackList &tracks)
{
    QStringList result;
    for (const Track &t : tracks) {
        result.append(t.videoId);
    }
    return result.join(u' ');
}

StreamManifest manifest(const QString &id, const QDateTime &expires)
{
    StreamManifest m;
    m.videoId = id;
    m.source = u"test"_s;
    m.expiresAt = expires;
    AudioStream s;
    s.itag = 251;
    s.codec = AudioStream::Codec::Opus;
    s.bitrate = 130000;
    s.contentLength = 1234567;
    s.url = QUrl(u"https://r.googlevideo.com/videoplayback?expire=1&sig=a%2Fb%3D&itag=251"_s);
    m.audio = {s};
    return m;
}

class FakeResolver : public StreamResolver
{
public:
    int calls = 0;
    QStringList invalidated;
    QDateTime expiresAt = QDateTime::currentDateTimeUtc().addSecs(3600);

    QFuture<Result<StreamManifest>> resolve(const QString &videoId) override
    {
        ++calls;
        return QtFuture::makeReadyValueFuture(Result<StreamManifest>(manifest(videoId, expiresAt)));
    }
    void invalidate(const QString &videoId) override
    {
        invalidated.append(videoId);
    }
};

Result<StreamManifest> wait(QFuture<Result<StreamManifest>> future)
{
    // Continuations attached with a context run through the event loop.
    QDeadlineTimer deadline(1000);
    while (!future.isFinished() && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    if (!future.isFinished()) {
        return fail(Error::Kind::Network, u"timed out"_s);
    }
    return future.result();
}

} // namespace

class StorageTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<Database> m_db;

private Q_SLOTS:
    void init()
    {
        auto db = Database::open(u":memory:"_s);
        QVERIFY2(db.has_value(), db ? "" : qPrintable(db.error().message));
        m_db = std::move(*db);
    }

    void cleanup()
    {
        m_db.reset();
    }

    void migrationsApplied()
    {
        QCOMPARE(m_db->schemaVersion(), 5);
    }

    void fileDatabasePersists()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"t.sqlite"_s);
        {
            auto db = Database::open(path);
            QVERIFY(db.has_value());
            QCOMPARE((*db)->schemaVersion(), 5);
            SqliteKeyValueStore(db->get()).setValue(u"k"_s, u"v"_s);
        }
        auto db = Database::open(path);
        QVERIFY(db.has_value());
        QCOMPARE((*db)->schemaVersion(), 5);
        QCOMPARE(SqliteKeyValueStore(db->get()).value(u"k"_s), u"v"_s);
    }

    void refusesALibraryFromANewerVersion()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"t.sqlite"_s);
        {
            auto db = Database::open(path);
            QVERIFY(db.has_value());
            QSqlQuery((*db)->connection()).exec(u"PRAGMA user_version = 99"_s);
        }
        const auto db = Database::open(path);
        QVERIFY(!db);
        QCOMPARE(db.error().kind, Error::Kind::Storage);
        QVERIFY2(db.error().message.contains(u"newer"_s), qPrintable(db.error().message));
    }

    void keyValueExpiry()
    {
        SqliteKeyValueStore kv(m_db.get());
        QVERIFY(!kv.value(u"a"_s));
        kv.setValue(u"a"_s, u"1"_s);
        QCOMPARE(kv.value(u"a"_s), u"1"_s);
        kv.setValue(u"b"_s, u"2"_s, QDateTime::currentDateTimeUtc().addSecs(-1));
        QVERIFY(!kv.value(u"b"_s));
        kv.remove(u"a"_s);
        QVERIFY(!kv.value(u"a"_s));
    }

    void manifestRoundTrip()
    {
        const StreamManifest original = manifest(u"v1"_s, QDateTime::fromSecsSinceEpoch(1800000000, QTimeZone::UTC));
        const auto copy = manifestFromJson(manifestToJson(original));
        QVERIFY(copy.has_value());
        QCOMPARE(copy->videoId, original.videoId);
        QCOMPARE(copy->expiresAt, original.expiresAt);
        QCOMPARE(copy->audio.size(), 1);
        QCOMPARE(copy->audio.first().url, original.audio.first().url);
        QCOMPARE(copy->audio.first().contentLength, 1234567);
        QCOMPARE(copy->audio.first().codec, AudioStream::Codec::Opus);
    }

    void streamCachePrune()
    {
        SqliteStreamCache cache(m_db.get());
        const QDateTime now = QDateTime::currentDateTimeUtc();
        cache.store(manifest(u"old"_s, now.addSecs(-10)));
        cache.store(manifest(u"new"_s, now.addSecs(3600)));
        cache.prune(now);
        QVERIFY(!cache.load(u"old"_s));
        QVERIFY(cache.load(u"new"_s));
    }

    void cachingResolverReusesUntilExpiry()
    {
        SqliteStreamCache cache(m_db.get());
        FakeResolver inner;
        CachingStreamResolver resolver(&inner, &cache);

        QVERIFY(wait(resolver.resolve(u"v1"_s)));
        QVERIFY(wait(resolver.resolve(u"v1"_s)));
        QCOMPARE(inner.calls, 1);

        resolver.invalidate(u"v1"_s);
        QCOMPARE(inner.invalidated, QStringList{u"v1"_s});
        QVERIFY(wait(resolver.resolve(u"v1"_s)));
        QCOMPARE(inner.calls, 2);

        // About to expire counts as expired.
        inner.expiresAt = QDateTime::currentDateTimeUtc().addSecs(30);
        QVERIFY(wait(resolver.resolve(u"v2"_s)));
        QVERIFY(wait(resolver.resolve(u"v2"_s)));
        QCOMPARE(inner.calls, 4);
    }

    void history()
    {
        SqliteLibrary library(m_db.get());
        QSignalSpy changed(&library, &Library::historyChanged);
        Track track;
        track.videoId = u"v1"_s;
        track.title = u"One"_s;
        library.recordPlay(track);
        library.recordPlay(track);
        QCOMPARE(library.recentlyPlayed().size(), 1);

        library.clearHistory();
        QCOMPARE(changed.count(), 3);
        QVERIFY(library.recentlyPlayed().isEmpty());
        QVERIFY(library.mostPlayed().isEmpty());

        // The oldest plays go past the limit.
        QSqlQuery query(m_db->connection());
        QVERIFY(query.exec(u"WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < %1)"
                           " INSERT INTO history (video_id, played_at) SELECT 'v1', i FROM n"_s.arg(SqliteLibrary::MaxHistoryPlays)));
        library.recordPlay(track);
        QVERIFY(query.exec(u"SELECT COUNT(*), MIN(played_at) FROM history"_s) && query.next());
        QCOMPARE(query.value(0).toInt(), SqliteLibrary::MaxHistoryPlays);
        QCOMPARE(query.value(1).toInt(), 2);
    }

    void favorites()
    {
        SqliteLibrary library(m_db.get());
        QSignalSpy changed(&library, &Library::favoritesChanged);

        library.setFavorite(track(u"a"_s), true);
        QTest::qWait(2); // distinct added_at
        library.setFavorite(track(u"b"_s), true);
        library.setFavorite(track(u"b"_s), true); // no-op
        QCOMPARE(changed.count(), 2);

        QVERIFY(library.isFavorite(u"a"_s));
        const TrackList favs = library.favorites();
        QCOMPARE(favs.size(), 2);
        QCOMPARE(favs.first().videoId, u"b"_s); // newest first
        QCOMPARE(favs.first().artists, (QStringList{u"Artist A"_s, u"Artist B"_s}));
        QCOMPARE(favs.first().thumbnail, QUrl(u"https://img/b"_s));

        library.setFavorite(track(u"a"_s), false);
        QVERIFY(!library.isFavorite(u"a"_s));
        QCOMPARE(library.favorites().size(), 1);
    }

    void favoritesAreAPlaylist()
    {
        SqliteLibrary library(m_db.get());
        const qint64 id = library.favoritesPlaylistId();
        QVERIFY(id > 0);
        QVERIFY(library.playlist(id)->favorites);
        // Not among the user's own, which can be renamed and deleted.
        const qint64 own = *library.createPlaylist(u"Own"_s);
        QCOMPARE(library.playlists().size(), 1);
        QCOMPARE(library.playlists().first().id, own);
        QVERIFY(!library.playlists().first().favorites);
        QVERIFY(!library.updatePlaylist(id, u"Renamed"_s, {}));
        QVERIFY(!library.deletePlaylist(id));
        // Each track once: the star adds, not addToPlaylist().
        QVERIFY(!library.addToPlaylist(id, {track(u"a"_s)}));

        library.setFavorite(track(u"a"_s), true);
        library.setFavorite(track(u"b"_s), true);
        library.setFavorite(track(u"c"_s), true);
        QCOMPARE(library.playlist(id)->trackCount, 3);
        QCOMPARE(library.favoritePosition(u"c"_s), 0); // the new one first
        QCOMPARE(library.favoritePosition(u"x"_s), -1);

        // What playlists do, announced as a change of favourites.
        QSignalSpy favoritesChanged(&library, &Library::favoritesChanged);
        QSignalSpy playlistChanged(&library, &Library::playlistChanged);
        QVERIFY(library.movePlaylistTrack(id, 0, 2));
        QCOMPARE(library.favoritePosition(u"c"_s), 2);
        QVERIFY(library.sortPlaylist(id, PlaylistOrder::Title, Qt::AscendingOrder));
        QCOMPARE(library.favoritePosition(u"a"_s), 0);
        QVERIFY(library.removeFromPlaylist(id, 0));
        QVERIFY(!library.isFavorite(u"a"_s));
        QCOMPARE(favoritesChanged.count(), 3);
        QCOMPARE(playlistChanged.count(), 3);
        QCOMPARE(playlistChanged.first().first().toLongLong(), id);
        QVERIFY(library.setPlaylistOffline(id, true));
        QCOMPARE(library.offlineTracks()->size(), 2);

        // Changes to other playlists are not about favourites.
        QVERIFY(library.addToPlaylist(own, {track(u"a"_s)}));
        QCOMPARE(favoritesChanged.count(), 3);
    }

    void createsAPlaylistFromData()
    {
        SqliteLibrary library(m_db.get());
        Track known = track(u"a"_s);
        library.setFavorite(known, true);
        Track stale = known;
        stale.title = u"Renamed by the file"_s;
        const QDateTime added = QDateTime::fromMSecsSinceEpoch(1000, QTimeZone::UTC);
        QSignalSpy changed(&library, &Library::playlistsChanged);

        const auto id = library.createPlaylist(PlaylistData{u" Imported "_s, u"D"_s, {{stale, added}, {track(u"b"_s), {}}, {track(u"a"_s), {}}}});
        QVERIFY(id);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(library.playlist(*id)->name, u"Imported"_s);
        const auto entries = library.playlistEntries(*id);
        QCOMPARE(entries.size(), 3);
        QCOMPARE(entries.at(0).track.title, known.title); // what the library knew stays
        QCOMPARE(entries.at(0).addedAt, added);
        QVERIFY(entries.at(1).addedAt.isValid()); // unknown: now
        QCOMPARE(entries.at(1).track.videoId, u"b"_s);
        QVERIFY(!library.createPlaylist(PlaylistData{u"  "_s, {}, {}}));
    }

    void restoresBackups()
    {
        SqliteLibrary library(m_db.get());
        const qint64 mine = *library.createPlaylist(u"Mine"_s);
        QVERIFY(library.addToPlaylist(mine, {track(u"a"_s), track(u"b"_s)}));
        library.setFavorite(track(u"a"_s), true);
        library.recordPlay(track(u"a"_s));
        const LibraryBackup saved = library.backup();
        QCOMPARE(saved.playlists.size(), 1);
        QCOMPARE(saved.favorites.size(), 1);
        QCOMPARE(saved.history.size(), 1);

        // Changes after the backup.
        QVERIFY(library.createPlaylist(u"Later"_s));
        library.setFavorite(track(u"c"_s), true);
        library.recordPlay(track(u"c"_s));

        // Merge: nothing goes, nothing twice.
        QSignalSpy favoritesChanged(&library, &Library::favoritesChanged);
        QSignalSpy historyChanged(&library, &Library::historyChanged);
        QVERIFY(library.restore(saved, RestoreMode::Merge));
        QCOMPARE(favoritesChanged.count(), 1);
        QCOMPARE(historyChanged.count(), 1);
        QCOMPARE(library.playlists().size(), 2); // "Mine" is already here
        QCOMPARE(library.favorites().size(), 2);
        QCOMPARE(library.backup().history.size(), 2);

        // A playlist the library does not have, and a favourite: added at the end.
        LibraryBackup other = saved;
        other.playlists.first().data.name = u"Mine, elsewhere"_s;
        other.favorites = {{track(u"d"_s), {}}};
        QVERIFY(library.restore(other, RestoreMode::Merge));
        QCOMPARE(library.playlists().size(), 3);
        QCOMPARE(library.favorites().last().videoId, u"d"_s);

        // Replace: as it was at the backup.
        QVERIFY(library.restore(saved, RestoreMode::Replace));
        QCOMPARE(library.playlists().size(), 1);
        QCOMPARE(library.playlists().first().name, u"Mine"_s);
        QCOMPARE(library.playlistTracks(library.playlists().first().id).size(), 2);
        QCOMPARE(library.favorites().size(), 1);
        QVERIFY(library.isFavorite(u"a"_s));
        QCOMPARE(library.backup().history.size(), 1);
        QCOMPARE(library.recentlyPlayed().first().videoId, u"a"_s);
        QVERIFY(library.playlist(library.favoritesPlaylistId())); // never deleted

        // Keeping offline comes back too.
        LibraryBackup offline = saved;
        offline.favoritesOffline = true;
        offline.playlists.first().offline = true;
        QVERIFY(library.restore(offline, RestoreMode::Replace));
        QVERIFY(library.playlist(library.favoritesPlaylistId())->offline);
        QVERIFY(library.playlists().first().offline);
    }

    void upgradesVersion4Database()
    {
        // Favourites of 0.1 become a playlist: in the same order, with their dates.
        QTemporaryDir dir;
        const QString path = dir.filePath(u"v4.sqlite"_s);
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"v4"_s);
            db.setDatabaseName(path);
            QVERIFY(db.open());
            QSqlQuery q(db);
            for (const auto &sql : {
                     u"CREATE TABLE kv (key TEXT PRIMARY KEY, value TEXT NOT NULL, expires_at INTEGER)"_s,
                     u"CREATE TABLE stream_cache (video_id TEXT PRIMARY KEY, expires_at INTEGER NOT NULL, manifest TEXT NOT NULL)"_s,
                     u"CREATE TABLE tracks (video_id TEXT PRIMARY KEY, title TEXT NOT NULL, artists TEXT NOT NULL, album TEXT NOT NULL DEFAULT '',"
                     " duration INTEGER NOT NULL DEFAULT 0, thumbnail TEXT NOT NULL DEFAULT '')"_s,
                     u"CREATE TABLE favorites (video_id TEXT PRIMARY KEY REFERENCES tracks(video_id), added_at INTEGER NOT NULL)"_s,
                     u"CREATE TABLE history (id INTEGER PRIMARY KEY AUTOINCREMENT, video_id TEXT NOT NULL REFERENCES tracks(video_id),"
                     " played_at INTEGER NOT NULL)"_s,
                     u"CREATE INDEX history_played_at ON history(played_at DESC)"_s,
                     u"CREATE TABLE playlists (id INTEGER PRIMARY KEY, name TEXT NOT NULL, description TEXT NOT NULL DEFAULT '',"
                     " created_at INTEGER NOT NULL, updated_at INTEGER NOT NULL, remote_id TEXT UNIQUE)"_s,
                     u"CREATE TABLE playlist_entries (id INTEGER PRIMARY KEY,"
                     " playlist_id INTEGER NOT NULL REFERENCES playlists(id) ON DELETE CASCADE,"
                     " position INTEGER NOT NULL, video_id TEXT NOT NULL REFERENCES tracks(video_id), added_at INTEGER NOT NULL)"_s,
                     u"CREATE INDEX playlist_entries_order ON playlist_entries(playlist_id, position)"_s,
                     u"CREATE INDEX playlist_entries_video ON playlist_entries(video_id)"_s,
                     u"CREATE INDEX favorites_added_at ON favorites(added_at DESC)"_s,
                     u"ALTER TABLE tracks ADD COLUMN album_id TEXT NOT NULL DEFAULT ''"_s,
                     u"ALTER TABLE tracks ADD COLUMN artist_ids TEXT NOT NULL DEFAULT '[]'"_s,
                     u"ALTER TABLE playlists ADD COLUMN offline INTEGER NOT NULL DEFAULT 0"_s,
                     u"INSERT INTO tracks (video_id, title, artists) VALUES ('a', 'A', '[]'), ('b', 'B', '[]'), ('c', 'C', '[]'), ('d', 'D', '[]')"_s,
                     u"INSERT INTO favorites VALUES ('a', 3000), ('b', 1000), ('c', 2000), ('d', 2000)"_s,
                     u"INSERT INTO playlists (name, created_at, updated_at, offline) VALUES ('Mine', 1, 1, 1)"_s,
                     u"INSERT INTO playlist_entries (playlist_id, position, video_id, added_at) VALUES (1, 0, 'b', 5)"_s,
                     u"PRAGMA user_version = 4"_s,
                 }) {
                QVERIFY2(q.exec(sql), qPrintable(sql));
            }
            q.finish();
            db.close();
        }
        QSqlDatabase::removeDatabase(u"v4"_s);

        auto db = Database::open(path);
        QVERIFY2(db.has_value(), db ? "" : qPrintable(db.error().message));
        QCOMPARE((*db)->schemaVersion(), 5);
        SqliteLibrary library(db->get());
        QStringList ids;
        for (const Track &t : library.favorites()) {
            ids.append(t.videoId);
        }
        QCOMPARE(ids, (QStringList{u"a"_s, u"c"_s, u"d"_s, u"b"_s})); // newest first, as shown
        QCOMPARE(library.favoriteAddedAt(u"c"_s).toMSecsSinceEpoch(), 2000);
        const auto favorites = library.playlist(library.favoritesPlaylistId());
        QCOMPARE(favorites->createdAt.toMSecsSinceEpoch(), 1000);
        QVERIFY(!favorites->offline);
        // The user's own playlist, untouched.
        QCOMPARE(library.playlists().size(), 1);
        QCOMPARE(library.playlists().first().name, u"Mine"_s);
        QVERIFY(library.playlists().first().offline);
        QCOMPARE(library.playlistTracks(1).size(), 1);
        QSqlQuery gone(db->get()->connection());
        QVERIFY(!gone.exec(u"SELECT 1 FROM favorites"_s));
    }

    void upgradesVersion1Database()
    {
        // A database left by the first release: favourites must survive v2.
        QTemporaryDir dir;
        const QString path = dir.filePath(u"v1.sqlite"_s);
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"v1"_s);
            db.setDatabaseName(path);
            QVERIFY(db.open());
            QSqlQuery q(db);
            for (const auto &sql : {
                     u"CREATE TABLE kv (key TEXT PRIMARY KEY, value TEXT NOT NULL, expires_at INTEGER)"_s,
                     u"CREATE TABLE stream_cache (video_id TEXT PRIMARY KEY, expires_at INTEGER NOT NULL, manifest TEXT NOT NULL)"_s,
                     u"CREATE TABLE tracks (video_id TEXT PRIMARY KEY, title TEXT NOT NULL, artists TEXT NOT NULL, album TEXT NOT NULL DEFAULT '',"
                     " duration INTEGER NOT NULL DEFAULT 0, thumbnail TEXT NOT NULL DEFAULT '')"_s,
                     u"CREATE TABLE favorites (video_id TEXT PRIMARY KEY REFERENCES tracks(video_id), added_at INTEGER NOT NULL)"_s,
                     u"CREATE TABLE history (id INTEGER PRIMARY KEY AUTOINCREMENT, video_id TEXT NOT NULL REFERENCES tracks(video_id),"
                     " played_at INTEGER NOT NULL)"_s,
                     u"CREATE INDEX history_played_at ON history(played_at DESC)"_s,
                     u"INSERT INTO tracks VALUES ('a', 'Old', '[\"X\"]', '', 100, '')"_s,
                     u"INSERT INTO favorites VALUES ('a', 1)"_s,
                     u"PRAGMA user_version = 1"_s,
                 }) {
                QVERIFY2(q.exec(sql), qPrintable(sql));
            }
            q.finish();
            db.close();
        }
        QSqlDatabase::removeDatabase(u"v1"_s);

        auto db = Database::open(path);
        QVERIFY2(db.has_value(), db ? "" : qPrintable(db.error().message));
        QCOMPARE((*db)->schemaVersion(), 5);
        SqliteLibrary library(db->get());
        QCOMPARE(library.favorites().size(), 1);
        const auto created = library.createPlaylist(u"New"_s);
        QVERIFY(created);
        // v4: playlists are not kept offline unless asked.
        QVERIFY(!library.playlist(*created)->offline);
        QVERIFY(library.setPlaylistOffline(*created, true));
        QVERIFY(library.playlist(*created)->offline);
        // v3: tracks from before know no album or artists to link to.
        const Track old = library.favorites().first();
        QVERIFY(old.albumId.isEmpty());
        QCOMPARE(old.artistIds, QStringList{QString()});
    }

    void keepsPlaylistsOffline()
    {
        SqliteLibrary library(m_db.get());
        const qint64 kept = *library.createPlaylist(u"Kept"_s);
        const qint64 other = *library.createPlaylist(u"Other"_s);
        const qint64 alsoKept = *library.createPlaylist(u"Also kept"_s);
        QVERIFY(library.addToPlaylist(kept, {track(u"a"_s), track(u"b"_s), track(u"a"_s)}));
        QVERIFY(library.addToPlaylist(other, {track(u"c"_s)}));
        QVERIFY(library.addToPlaylist(alsoKept, {track(u"b"_s), track(u"d"_s)}));
        QVERIFY(library.offlineTracks()->isEmpty());

        QSignalSpy changed(&library, &Library::playlistsChanged);
        const QDateTime updated = library.playlist(kept)->updatedAt;
        QVERIFY(library.setPlaylistOffline(kept, true));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(library.playlist(kept)->updatedAt, updated);
        QCOMPARE(*library.offlineTracks(), (QStringList{u"a"_s, u"b"_s}));
        QVERIFY(library.setPlaylistOffline(alsoKept, true));
        QStringList all = *library.offlineTracks();
        all.sort();
        QCOMPARE(all, (QStringList{u"a"_s, u"b"_s, u"d"_s}));

        // Added later: kept too.
        QVERIFY(library.addToPlaylist(kept, {track(u"e"_s)}));
        QVERIFY(library.offlineTracks()->contains(u"e"_s));
        QVERIFY(library.setPlaylistOffline(alsoKept, false));
        QVERIFY(!library.offlineTracks()->contains(u"d"_s));
        QVERIFY(library.deletePlaylist(kept));
        QVERIFY(library.offlineTracks()->isEmpty());
        QVERIFY(!library.setPlaylistOffline(kept, true));

        // A failing query is an error, not "nothing to keep".
        QSqlQuery breaker(m_db->connection());
        QVERIFY(breaker.exec(u"ALTER TABLE playlist_entries RENAME TO gone"_s));
        QVERIFY(!library.offlineTracks());
        QVERIFY(breaker.exec(u"ALTER TABLE gone RENAME TO playlist_entries"_s));
    }

    void sortsPlaylists()
    {
        SqliteLibrary library(m_db.get());
        const auto id = library.createPlaylist(u"Mixed"_s);
        QVERIFY(id);
        const auto song = [](const QString &id, const QString &title, int duration) {
            Track t = track(id);
            t.title = title;
            t.durationSeconds = duration;
            return t;
        };
        // Added in two goes; "b" twice.
        QVERIFY(library.addToPlaylist(*id, {song(u"b"_s, u"élan"_s, 300), song(u"c"_s, u"Track 10"_s, 100)}));
        QTest::qWait(5); // a later added_at
        QVERIFY(library.addToPlaylist(*id, {song(u"a"_s, u"Zebra"_s, 200), song(u"d"_s, u"track 2"_s, 300)}));
        QVERIFY(library.addToPlaylist(*id, {song(u"b"_s, u"élan"_s, 300)}));
        const auto order = [&] {
            return ids(library.playlistTracks(*id));
        };
        QCOMPARE(order(), u"b c a d b"_s);
        const QList<qint64> manual = library.playlistOrder(*id);

        // Accents and case aside, numbers by value: "élan", "Track 2", "Track 10".
        QVERIFY(library.sortPlaylist(*id, PlaylistOrder::Title, Qt::AscendingOrder));
        QCOMPARE(order(), u"b b d c a"_s);
        QVERIFY(library.sortPlaylist(*id, PlaylistOrder::Title, Qt::DescendingOrder));
        QCOMPARE(order(), u"a c d b b"_s);
        // Equal durations keep their order.
        QVERIFY(library.sortPlaylist(*id, PlaylistOrder::Duration, Qt::AscendingOrder));
        QCOMPARE(order(), u"c a d b b"_s);
        QVERIFY(library.sortPlaylist(*id, PlaylistOrder::Duration, Qt::DescendingOrder));
        QCOMPARE(order(), u"d b b a c"_s);
        QVERIFY(library.sortPlaylist(*id, PlaylistOrder::Added, Qt::DescendingOrder));
        QCOMPARE(order(), u"b d a c b"_s);
        QVERIFY(library.sortPlaylist(*id, PlaylistOrder::Added, Qt::AscendingOrder));
        QCOMPARE(order(), u"b c a d b"_s);

        // Undo puts back exactly what was, repeats included.
        QVERIFY(library.sortPlaylist(*id, PlaylistOrder::Title, Qt::AscendingOrder));
        QVERIFY(library.setPlaylistOrder(*id, manual));
        QCOMPARE(library.playlistOrder(*id), manual);
        // Not over a changed playlist.
        QVERIFY(library.removeFromPlaylist(*id, 0));
        QVERIFY(!library.setPlaylistOrder(*id, manual));
        QVERIFY(!library.sortPlaylist(12345, PlaylistOrder::Title, Qt::AscendingOrder));
    }

    void importsPlaylistsOfTheService()
    {
        SqliteLibrary library(m_db.get());
        QVERIFY(!library.playlistIdForRemote(u"VLx"_s));

        const auto id = library.importPlaylist(u"VLx"_s, u"Presenting Daft Punk"_s, u"Hits."_s, {track(u"a"_s), track(u"b"_s)});
        QVERIFY(id);
        QCOMPARE(library.playlistIdForRemote(u"VLx"_s), id);
        const auto saved = library.playlist(*id);
        QVERIFY(saved);
        QCOMPARE(saved->name, u"Presenting Daft Punk"_s);
        QCOMPARE(saved->description, u"Hits."_s);
        QCOMPARE(saved->remoteId, u"VLx"_s);
        QCOMPARE(library.playlistTracks(*id).size(), 2);

        // A copy: the user may rename it; saving again only brings the tracks
        // up to date.
        QVERIFY(library.updatePlaylist(*id, u"Mine now"_s, {}));
        QSignalSpy changed(&library, &Library::playlistChanged);
        QCOMPARE(library.importPlaylist(u"VLx"_s, u"Presenting Daft Punk"_s, {}, {track(u"c"_s)}), id);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(library.playlists().size(), 1);
        QCOMPARE(library.playlist(*id)->name, u"Mine now"_s);
        const TrackList tracks = library.playlistTracks(*id);
        QCOMPARE(tracks.size(), 1);
        QCOMPARE(tracks.first().videoId, u"c"_s);

        // The user's own playlists have none.
        const auto own = library.createPlaylist(u"Own"_s);
        QVERIFY(library.playlist(*own)->remoteId.isEmpty());
        QVERIFY(!library.importPlaylist(QString(), u"No id"_s, {}, {}));

        // Deleted, it can be saved anew.
        QVERIFY(library.deletePlaylist(*id));
        QVERIFY(!library.playlistIdForRemote(u"VLx"_s));
        QVERIFY(library.importPlaylist(u"VLx"_s, u"Presenting Daft Punk"_s, {}, {track(u"a"_s)}));
    }

    void tracksKeepTheirLinks()
    {
        SqliteLibrary library(m_db.get());
        Track linked = track(u"a"_s);
        linked.albumId = u"MPREb_1"_s;
        linked.artistIds = {u"UC1"_s, QString()};
        library.setFavorite(linked, true);
        QCOMPARE(library.favorites().first().albumId, u"MPREb_1"_s);
        QCOMPARE(library.favorites().first().artistIds, (QStringList{u"UC1"_s, QString()}));

        // Seen again without links (e.g. from a source that has none): keep them.
        library.setFavorite(track(u"a"_s), false);
        library.setFavorite(track(u"a"_s), true);
        QCOMPARE(library.favorites().first().albumId, u"MPREb_1"_s);
        QCOMPARE(library.favorites().first().artistIds, (QStringList{u"UC1"_s, QString()}));

        // Another album or other artists: the old ids would point elsewhere.
        Track moved = track(u"a"_s);
        moved.album = u"Best of"_s;
        moved.artists = {u"Artist A"_s};
        library.setFavorite(moved, false);
        library.setFavorite(moved, true);
        QVERIFY(library.favorites().first().albumId.isEmpty());
        QCOMPARE(library.favorites().first().artistIds, QStringList{QString()});
    }

    void favoriteUndoKeepsPosition()
    {
        SqliteLibrary library(m_db.get());
        library.setFavorite(track(u"a"_s), true);
        QTest::qWait(2);
        library.setFavorite(track(u"b"_s), true);
        const QDateTime addedA = library.favoriteAddedAt(u"a"_s);
        QVERIFY(addedA.isValid());

        library.setFavorite(track(u"c"_s), true);
        QCOMPARE(library.favoritePosition(u"a"_s), 2);

        library.setFavorite(track(u"a"_s), false);
        QVERIFY(!library.favoriteAddedAt(u"a"_s).isValid());
        library.setFavorite(track(u"a"_s), true, addedA, 2);
        QCOMPARE(library.favoriteAddedAt(u"a"_s), addedA);
        QCOMPARE(library.favorites().last().videoId, u"a"_s); // where it was
        // Past the end: at the end.
        library.setFavorite(track(u"a"_s), false);
        library.setFavorite(track(u"a"_s), true, addedA, 99);
        QCOMPARE(library.favoritePosition(u"a"_s), 2);
    }

    void trackMetadataUpdatesWithoutLosingData()
    {
        SqliteLibrary library(m_db.get());
        library.setFavorite(track(u"a"_s), true);

        // A sparser record of the same track (as history might carry): the title
        // updates, album/duration/thumbnail are kept, the favourite survives.
        Track sparse;
        sparse.videoId = u"a"_s;
        sparse.title = u"Renamed"_s;
        sparse.artists = {u"Artist A"_s};
        library.recordPlay(sparse);

        const Track stored = library.favorites().value(0);
        QCOMPARE(stored.title, u"Renamed"_s);
        QCOMPARE(stored.album, u"Album"_s);
        QCOMPARE(stored.durationSeconds, 200);
        QCOMPARE(stored.thumbnail, QUrl(u"https://img/a"_s));
    }

    void playlistLifecycle()
    {
        SqliteLibrary library(m_db.get());
        QSignalSpy listChanged(&library, &Library::playlistsChanged);
        QSignalSpy contentChanged(&library, &Library::playlistChanged);

        QVERIFY(!library.createPlaylist(u"   "_s));
        const auto id = library.createPlaylist(u"  Road trip "_s, u"Songs for the car"_s);
        QVERIFY(id);
        QCOMPARE(listChanged.count(), 1);

        auto p = library.playlist(*id);
        QVERIFY(p);
        QCOMPARE(p->name, u"Road trip"_s);
        QCOMPARE(p->description, u"Songs for the car"_s);
        QCOMPARE(p->trackCount, 0);
        QVERIFY(p->thumbnail.isEmpty());

        // Repeats are allowed; order is insertion order.
        QVERIFY(library.addToPlaylist(*id, {track(u"a"_s), track(u"b"_s)}));
        QVERIFY(library.addToPlaylist(*id, {track(u"a"_s)}));
        QCOMPARE(contentChanged.count(), 2);
        QCOMPARE(contentChanged.last().first().toLongLong(), *id);

        const auto ids = [&] {
            QStringList result;
            for (const Track &t : library.playlistTracks(*id)) {
                result.append(t.videoId);
            }
            return result;
        };
        QCOMPARE(ids(), (QStringList{u"a"_s, u"b"_s, u"a"_s}));

        p = library.playlist(*id);
        QCOMPARE(p->trackCount, 3);
        QCOMPARE(p->durationSeconds, 600);
        QCOMPARE(p->thumbnail, QUrl(u"https://img/a"_s));

        QVERIFY(library.updatePlaylist(*id, u"Trip"_s, {}));
        QCOMPARE(library.playlist(*id)->name, u"Trip"_s);
        QVERIFY(!library.updatePlaylist(*id + 100, u"X"_s, {}));
        QVERIFY(!library.addToPlaylist(*id + 100, {track(u"c"_s)}));

        QVERIFY(library.deletePlaylist(*id));
        QVERIFY(!library.playlist(*id));
        QVERIFY(library.playlistTracks(*id).isEmpty());
        QVERIFY(!library.deletePlaylist(*id));

        // The entries went with it, the tracks stay (other lists may use them).
        QSqlQuery q(m_db->connection());
        QVERIFY(q.exec(u"SELECT COUNT(*) FROM playlist_entries"_s) && q.next());
        QCOMPARE(q.value(0).toInt(), 0);
        QVERIFY(q.exec(u"SELECT COUNT(*) FROM tracks"_s) && q.next());
        QCOMPARE(q.value(0).toInt(), 2);
    }

    void playlistReorderAndRemove()
    {
        SqliteLibrary library(m_db.get());
        const qint64 id = *library.createPlaylist(u"P"_s);
        library.addToPlaylist(id, {track(u"a"_s), track(u"b"_s), track(u"c"_s), track(u"d"_s)});
        const auto ids = [&] {
            QString result;
            for (const Track &t : library.playlistTracks(id)) {
                result += t.videoId;
            }
            return result;
        };

        QVERIFY(library.movePlaylistTrack(id, 0, 2));
        QCOMPARE(ids(), u"bcad"_s);
        QVERIFY(library.movePlaylistTrack(id, 3, 0));
        QCOMPARE(ids(), u"dbca"_s);
        QVERIFY(library.movePlaylistTrack(id, 1, 1));
        QVERIFY(!library.movePlaylistTrack(id, 0, 4));
        QVERIFY(!library.movePlaylistTrack(id, -1, 0));

        QVERIFY(library.removeFromPlaylist(id, 1));
        QCOMPARE(ids(), u"dca"_s);
        QVERIFY(!library.removeFromPlaylist(id, 3));
        // Positions stay dense: appending goes right after the last.
        library.addToPlaylist(id, {track(u"e"_s)});
        QCOMPARE(ids(), u"dcae"_s);
        QVERIFY(library.movePlaylistTrack(id, 3, 0));
        QCOMPARE(ids(), u"edca"_s);
    }

    void playlistsNewestFirst()
    {
        SqliteLibrary library(m_db.get());
        const qint64 a = *library.createPlaylist(u"A"_s);
        QTest::qWait(2);
        const qint64 b = *library.createPlaylist(u"B"_s);
        QCOMPARE(library.playlists().first().id, b);
        QTest::qWait(2);
        library.addToPlaylist(a, {track(u"x"_s)}); // touching moves it up
        QCOMPARE(library.playlists().first().id, a);
        QCOMPARE(library.playlists().size(), 2);
    }

    void historyIsDistinctAndRecentFirst()
    {
        SqliteLibrary library(m_db.get());
        library.recordPlay(track(u"a"_s));
        QTest::qWait(2);
        library.recordPlay(track(u"b"_s));
        QTest::qWait(2);
        library.recordPlay(track(u"a"_s));

        const TrackList recent = library.recentlyPlayed();
        QCOMPARE(recent.size(), 2);
        QCOMPARE(recent.at(0).videoId, u"a"_s);
        QCOMPARE(recent.at(1).videoId, u"b"_s);
        QCOMPARE(library.recentlyPlayed(1).size(), 1);
    }

    void mostPlayedByCountThenRecency()
    {
        SqliteLibrary library(m_db.get());
        QVERIFY(library.mostPlayed().isEmpty());
        for (const QString &id : {u"a"_s, u"a"_s, u"b"_s, u"c"_s}) {
            library.recordPlay(track(id));
            QTest::qWait(2);
        }
        QStringList ids;
        for (const Track &t : library.mostPlayed()) {
            ids.append(t.videoId);
        }
        QCOMPARE(ids, (QStringList{u"a"_s, u"c"_s, u"b"_s}));
        QCOMPARE(library.mostPlayed(1).size(), 1);
    }
};

QTEST_GUILESS_MAIN(StorageTest)
#include "storage_test.moc"
