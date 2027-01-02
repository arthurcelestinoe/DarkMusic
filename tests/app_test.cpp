// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// What the UI does with playlists and the queue, on an in-memory library.

#include "FakeAudio.h"
#include "app/AppContext.h"
#include "app/BackupManager.h"
#include "app/HomeModel.h"
#include "app/CatalogListModel.h"
#include "app/EnglishOnly.h"
#include "app/MediaControlsBridge.h"
#include "app/LyricsModel.h"
#include "app/PlaylistManager.h"
#include "app/Settings.h"
#include "app/SingleInstance.h"
#include "storage/Database.h"
#include "storage/SqliteKeyValueStore.h"
#include "storage/SqliteLibrary.h"

#include <QFileInfo>
#include <QMediaPlayer>
#include <QNetworkAccessManager>
#include <QPromise>
#include <QSet>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>

using namespace Qt::StringLiterals;
using namespace DarkMusic;

namespace
{
Track track(const QString &id)
{
    Track t;
    t.videoId = id;
    t.title = u"Title "_s + id;
    return t;
}

class FakeControls : public MediaControls
{
public:
    State shown;
    int updates = 0;
    void update(const State &state) override
    {
        shown = state;
        ++updates;
    }
    void setCover(const QByteArray &) override
    {
    }
};

class NoProvider : public MusicProvider
{
public:
    QFuture<Result<TrackList>> searchSongs(const QString &) override
    {
        return QtFuture::makeReadyValueFuture(Result<TrackList>(TrackList{}));
    }
    QFuture<Result<CatalogItemList>> searchCatalog(const QString &, CatalogItem::Kind) override
    {
        return QtFuture::makeReadyValueFuture(Result<CatalogItemList>(CatalogItemList{}));
    }
    QFuture<Result<Album>> album(const QString &) override
    {
        return QtFuture::makeReadyValueFuture(Result<Album>(fail(Error::Kind::Network, u"offline"_s)));
    }
    QFuture<Result<Artist>> artist(const QString &) override
    {
        return QtFuture::makeReadyValueFuture(Result<Artist>(fail(Error::Kind::Network, u"offline"_s)));
    }
    QFuture<Result<CatalogPlaylist>> playlist(const QString &) override
    {
        return QtFuture::makeReadyValueFuture(Result<CatalogPlaylist>(fail(Error::Kind::Network, u"offline"_s)));
    }
    QFuture<Result<Track>> track(const QString &) override
    {
        return QtFuture::makeReadyValueFuture(Result<Track>(fail(Error::Kind::Network, u"offline"_s)));
    }
    QFuture<Result<QList<Shelf>>> home() override
    {
        return QtFuture::makeReadyValueFuture(Result<QList<Shelf>>(fail(Error::Kind::Network, u"offline"_s)));
    }
};

//! Answers catalogue requests when told to, in any order.
class FakeCatalog : public NoProvider
{
public:
    QList<std::pair<QString, std::shared_ptr<QPromise<Result<CatalogItemList>>>>> searches;
    bool failAlbum = false;

    QFuture<Result<CatalogItemList>> searchCatalog(const QString &query, CatalogItem::Kind) override
    {
        auto promise = std::make_shared<QPromise<Result<CatalogItemList>>>();
        promise->start();
        searches.append({query, promise});
        return promise->future();
    }
    void answerSearch(int i)
    {
        CatalogItem item;
        item.id = u"MPREb_"_s + searches[i].first;
        item.title = searches[i].first;
        searches[i].second->addResult(Result<CatalogItemList>(CatalogItemList{item}));
        searches[i].second->finish();
    }
    QFuture<Result<Album>> album(const QString &id) override
    {
        if (failAlbum) {
            return QtFuture::makeReadyValueFuture(Result<Album>(fail(Error::Kind::Network, u"offline"_s)));
        }
        Album album;
        album.id = id;
        album.title = u"Discovery"_s;
        album.artists = {u"Daft Punk"_s};
        album.artistId = u"UC1"_s;
        album.tracks = {::track(u"a"_s), ::track(u"b"_s)};
        return QtFuture::makeReadyValueFuture(Result<Album>(album));
    }
    QFuture<Result<Artist>> artist(const QString &id) override
    {
        Artist artist;
        artist.id = id;
        artist.name = u"Daft Punk"_s;
        artist.topSongs = {::track(u"t"_s)};
        CatalogItem item;
        item.id = u"MPREb_1"_s;
        artist.shelves = {Shelf{u"Albums"_s, {item}, {}}};
        return QtFuture::makeReadyValueFuture(Result<Artist>(artist));
    }
    std::optional<TrackList> playlistTracks; //!< instead of the usual two
    bool playlistComplete = true;
    QFuture<Result<CatalogPlaylist>> playlist(const QString &id) override
    {
        Track linked = ::track(u"l"_s);
        linked.artists = {u"Daft Punk"_s, u"Unlinked"_s};
        linked.artistIds = {u"UC1"_s, QString()};
        linked.album = u"Discovery"_s;
        linked.albumId = u"MPREb_1"_s;
        CatalogPlaylist playlist;
        playlist.id = id;
        playlist.title = u"Presenting Daft Punk"_s;
        playlist.author = u"YouTube Music"_s;
        playlist.tracks = playlistTracks.value_or(TrackList{linked, ::track(u"m"_s)});
        playlist.complete = playlistComplete;
        return QtFuture::makeReadyValueFuture(Result<CatalogPlaylist>(playlist));
    }
    int trackRequests = 0;
    QFuture<Result<Track>> track(const QString &videoId) override
    {
        ++trackRequests;
        if (videoId == u"offline"_s) {
            return QtFuture::makeReadyValueFuture(Result<Track>(fail(Error::Kind::Network, u"offline"_s)));
        }
        Track found = ::track(videoId);
        found.artists = {u"Daft Punk"_s};
        if (videoId != u"upload"_s) {
            found.artistIds = {u"UC1"_s};
            found.album = u"Discovery"_s;
            found.albumId = u"MPREb_1"_s;
        }
        return QtFuture::makeReadyValueFuture(Result<Track>(found));
    }
};

QString ids(const TrackList &tracks)
{
    QString result;
    for (const Track &t : tracks) {
        result += t.videoId;
    }
    return result;
}
}

class AppTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void createOpenRenameDelete()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        PlaylistManager manager(&library);

        QVERIFY(!manager.create(u"  "_s));
        QVERIFY(manager.create(u"Trip"_s));
        QCOMPARE(manager.list()->rowCount(), 1);
        const qint64 id = manager.list()->index(0).data(PlaylistListModel::PlaylistIdRole).toLongLong();

        manager.open(id);
        QCOMPARE(manager.openName(), u"Trip"_s);
        QSignalSpy renamed(&manager, &PlaylistManager::openNameChanged);
        QVERIFY(!manager.renameOpen(u" "_s));
        QVERIFY(manager.renameOpen(u"Beach"_s));
        QCOMPARE(renamed.count(), 1);
        QCOMPARE(manager.openName(), u"Beach"_s);
        QCOMPARE(manager.list()->index(0).data(PlaylistListModel::NameRole).toString(), u"Beach"_s);

        library.addToPlaylist(id, {track(u"a"_s)});
        QCOMPARE(manager.openTracks()->rowCount(), 1);
        QVERIFY(manager.deleteOpen());
        QCOMPARE(manager.list()->rowCount(), 0);
        QCOMPARE(manager.openTracks()->rowCount(), 0);
        QVERIFY(!manager.deleteOpen());
    }

    void exportsAndImportsPlaylists()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        PlaylistManager manager(&library);
        const qint64 id = *library.createPlaylist(u"Road / trip: *best*"_s);
        QVERIFY(library.addToPlaylist(id, {track(u"a"_s), track(u"b"_s)}));
        manager.open(id);
        QCOMPARE(manager.exportFileName(), u"Road _ trip_ _best_.json"_s);

        QTemporaryDir dir;
        const QUrl file = QUrl::fromLocalFile(dir.filePath(u"out.json"_s));
        QSignalSpy exported(&manager, &PlaylistManager::exported);
        manager.exportOpen(file);
        QCOMPARE(exported.count(), 1);

        QSignalSpy imported(&manager, &PlaylistManager::imported);
        manager.importFile(file, u"Fallback"_s);
        QCOMPARE(imported.count(), 1);
        const qint64 copy = imported.first().at(0).toLongLong();
        QVERIFY(copy != id);
        QCOMPARE(imported.first().at(1).toString(), u"Road / trip: *best*"_s);
        QCOMPARE(imported.first().at(2).toInt(), 0);
        QCOMPARE(library.playlistTracks(copy).size(), 2);
        QCOMPARE(library.playlistTracks(copy).last().videoId, u"b"_s);
        QCOMPARE(library.playlists().size(), 2);

        // Anything else is refused, and says whether a newer version made it.
        QSignalSpy failed(&manager, &PlaylistManager::importFailed);
        QFile other(dir.filePath(u"other.json"_s));
        QVERIFY(other.open(QIODevice::WriteOnly));
        other.write(R"({"format": "darkmusic.playlist", "version": 9, "tracks": []})");
        other.close();
        manager.importFile(QUrl::fromLocalFile(other.fileName()), u"Fallback"_s);
        manager.importFile(QUrl::fromLocalFile(dir.filePath(u"missing.json"_s)), u"Fallback"_s);
        QCOMPARE(failed.count(), 2);
        QCOMPARE(failed.at(0).first().toBool(), true);
        QCOMPARE(failed.at(1).first().toBool(), false);
        QCOMPARE(library.playlists().size(), 2);

        // No name in the file: the one given.
        QVERIFY(other.open(QIODevice::WriteOnly | QIODevice::Truncate));
        other.write(R"({"format": "darkmusic.playlist", "version": 1, "tracks": [{"videoId": "c", "title": "C"}]})");
        other.close();
        manager.importFile(QUrl::fromLocalFile(other.fileName()), u"Fallback"_s);
        QCOMPARE(imported.last().at(1).toString(), u"Fallback"_s);

        // A folder that is not there: nothing written, and said so.
        QSignalSpy exportFailed(&manager, &PlaylistManager::exportFailed);
        manager.exportOpen(QUrl::fromLocalFile(dir.filePath(u"no/such/dir/x.json"_s)));
        QCOMPARE(exportFailed.count(), 1);
    }

    void homeShelvesForQml()
    {
        struct HomeProvider : NoProvider {
            int asked = 0;
            QFuture<Result<QList<Shelf>>> home() override
            {
                ++asked;
                CatalogItem album;
                album.id = u"MPREb_1"_s;
                album.title = u"Album"_s;
                return QtFuture::makeReadyValueFuture(
                    Result<QList<Shelf>>(QList<Shelf>{Shelf{u"New releases"_s, {album}, {}}, Shelf{u"Songs"_s, {}, {::track(u"a"_s), ::track(u"b"_s)}}}));
            }
        };
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        QTemporaryDir dir;
        HomeProvider provider;
        HomeFeed feed(&provider, dir.filePath(u"home.json"_s));
        HomeModel home(&feed, &library);
        QVERIFY(home.shelves().isEmpty());
        QVERIFY(home.fetchedAt().isEmpty());

        home.load();
        QTRY_COMPARE(home.shelves().size(), 2);
        QVERIFY(!home.busy());
        QVERIFY(!home.fetchedAt().isEmpty());
        const QVariantMap albums = home.shelves().first().toMap();
        QCOMPARE(albums.value(u"title"_s).toString(), u"New releases"_s);
        QCOMPARE(qobject_cast<CatalogListModel *>(albums.value(u"items"_s).value<QObject *>())->rowCount(), 1);
        QCOMPARE(qobject_cast<TrackListModel *>(albums.value(u"tracks"_s).value<QObject *>())->rowCount(), 0);
        const QVariantMap songs = home.shelves().last().toMap();
        QCOMPARE(qobject_cast<TrackListModel *>(songs.value(u"tracks"_s).value<QObject *>())->rowCount(), 2);

        // Recent: not fetched again on the next visit, and the models stay.
        QObject *items = albums.value(u"items"_s).value<QObject *>();
        home.load();
        QCOMPARE(provider.asked, 1);
        QCOMPARE(home.shelves().first().toMap().value(u"items"_s).value<QObject *>(), items);
    }

    void backsUpAndRestores()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        Storage::SqliteKeyValueStore store(db->get());
        Settings settings(&store);
        BackupManager backup(&library, &settings);
        library.setFavorite(track(u"a"_s), true);
        settings.setLowAudioQuality(true);
        QVERIFY(backup.fileName().startsWith(u"DarkMusic backup "_s));

        QTemporaryDir dir;
        const QUrl file = QUrl::fromLocalFile(dir.filePath(u"backup.json"_s));
        QSignalSpy saved(&backup, &BackupManager::saved);
        backup.save(file);
        QCOMPARE(saved.count(), 1);

        library.setFavorite(track(u"a"_s), false);
        library.setFavorite(track(u"b"_s), true);
        settings.setLowAudioQuality(false);

        // Nothing changes until the user chooses.
        QSignalSpy inspected(&backup, &BackupManager::inspected);
        backup.inspect(file);
        QCOMPARE(inspected.count(), 1);
        QCOMPARE(inspected.first().at(0).toInt(), 0); // playlists
        QCOMPARE(inspected.first().at(1).toInt(), 1); // favourites
        QVERIFY(!inspected.first().at(3).toString().isEmpty());
        QVERIFY(library.isFavorite(u"b"_s));

        // Merge keeps this device's settings; replace takes the backup's.
        QSignalSpy restored(&backup, &BackupManager::restored);
        backup.restore(true);
        QCOMPARE(restored.count(), 1);
        QVERIFY(library.isFavorite(u"a"_s) && library.isFavorite(u"b"_s));
        QVERIFY(!settings.lowAudioQuality());
        backup.inspect(file);
        backup.restore(false);
        QCOMPARE(restored.count(), 2);
        QVERIFY(library.isFavorite(u"a"_s) && !library.isFavorite(u"b"_s));
        QVERIFY(settings.lowAudioQuality());

        // Once restored, or cancelled, there is nothing to restore.
        QSignalSpy restoreFailed(&backup, &BackupManager::restoreFailed);
        backup.restore(false);
        backup.inspect(file);
        backup.cancel();
        backup.restore(false);
        QCOMPARE(restoreFailed.count(), 2);

        QSignalSpy inspectFailed(&backup, &BackupManager::inspectFailed);
        backup.inspect(QUrl::fromLocalFile(dir.filePath(u"missing.json"_s)));
        QCOMPARE(inspectFailed.count(), 1);
    }

    void keepsPlaylistsOffline()
    {
        struct FakeOffline : OfflineTracks {
            QStringList wanted;
            QSet<QString> available;
            bool outOfSpace = false;
            bool held = false;
            bool isOutOfSpace() const override
            {
                return outOfSpace;
            }
            bool isHeld() const override
            {
                return held;
            }
            bool isAvailable(const QString &videoId) const override
            {
                return available.contains(videoId);
            }
            void setWanted(const QStringList &videoIds) override
            {
                wanted = videoIds;
            }
        };
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        FakeOffline offline;
        PlaylistManager manager(&library, &offline);
        QVERIFY(manager.offlineSupported());
        QVERIFY(manager.create(u"Trip"_s));
        const qint64 id = manager.list()->index(0).data(PlaylistListModel::PlaylistIdRole).toLongLong();
        library.addToPlaylist(id, {track(u"a"_s), track(u"b"_s)});
        manager.open(id);
        QVERIFY(!manager.openOffline());
        QVERIFY(offline.wanted.isEmpty());

        QSignalSpy offlineChanged(&manager, &PlaylistManager::openOfflineChanged);
        manager.setOpenOffline(true);
        QVERIFY(manager.openOffline());
        QCOMPARE(offlineChanged.count(), 1);
        QVERIFY(manager.list()->index(0).data(PlaylistListModel::OfflineRole).toBool());
        QCOMPARE(offline.wanted, (QStringList{u"a"_s, u"b"_s}));

        // Downloads show as they finish.
        QCOMPARE(manager.openDownloaded(), 0);
        offline.available.insert(u"a"_s);
        Q_EMIT offline.changed();
        QCOMPARE(manager.openDownloaded(), 1);
        QVERIFY(!manager.offlineOutOfSpace());
        offline.outOfSpace = true;
        Q_EMIT offline.changed();
        QVERIFY(manager.offlineOutOfSpace());
        offline.outOfSpace = false;
        Q_EMIT offline.changed();
        QVERIFY(!manager.offlineHeld());
        offline.held = true;
        Q_EMIT offline.changed();
        QVERIFY(manager.offlineHeld());
        offline.held = false;
        Q_EMIT offline.changed();

        // Added later: wanted too.
        library.addToPlaylist(id, {track(u"c"_s)});
        QCOMPARE(offline.wanted, (QStringList{u"a"_s, u"b"_s, u"c"_s}));

        // The library failing to tell what is kept: the files stay.
        {
            QSqlQuery breaker(db->get()->connection());
            QVERIFY(breaker.exec(u"ALTER TABLE playlist_entries RENAME TO gone"_s));
            Q_EMIT library.playlistsChanged();
            QCOMPARE(offline.wanted, (QStringList{u"a"_s, u"b"_s, u"c"_s}));
            QVERIFY(breaker.exec(u"ALTER TABLE gone RENAME TO playlist_entries"_s));
        }
        manager.open(id); // closed while its tracks could not be read

        manager.setOpenOffline(false);
        QVERIFY(offline.wanted.isEmpty());

        // Without anything to keep audio in: the option is not there.
        PlaylistManager plain(&library);
        QVERIFY(!plain.offlineSupported());
    }

    void addChosenTrackOnce()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        PlaylistManager manager(&library);
        QSignalSpy asked(&manager, &PlaylistManager::choiceRequested);
        QSignalSpy added(&manager, &PlaylistManager::trackAdded);
        QSignalSpy already(&manager, &PlaylistManager::trackAlreadyThere);
        QSignalSpy failed(&manager, &PlaylistManager::failed);

        manager.choosePlaylistFor(Track{}); // nothing playing
        QCOMPARE(asked.count(), 0);

        TrackListModel model(&library);
        model.setTracks({track(u"a"_s), track(u"b"_s)});
        manager.choosePlaylistFor(&model, 1);
        QCOMPARE(asked.count(), 1);
        model.setTracks({}); // the list may change while the user chooses

        QVERIFY(manager.createWithChosen(u"P"_s));
        QCOMPARE(added.count(), 1);
        const Playlist p = library.playlists().constFirst();
        QCOMPARE(ids(library.playlistTracks(p.id)), u"b"_s);

        manager.addChosenTo(p.id);
        QCOMPARE(already.count(), 1);
        QCOMPARE(added.count(), 1);
        QCOMPARE(library.playlist(p.id)->trackCount, 1);

        manager.addChosenTo(p.id + 100);
        QCOMPARE(failed.count(), 1);
    }

    void removeAndUndo()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        PlaylistManager manager(&library);
        const qint64 id = *library.createPlaylist(u"P"_s);
        library.addToPlaylist(id, {track(u"a"_s), track(u"b"_s), track(u"c"_s)});
        manager.open(id);

        manager.removeTrack(1);
        QCOMPARE(ids(manager.openTracks()->tracks()), u"ac"_s);
        manager.undoRemoveTrack();
        QCOMPARE(ids(manager.openTracks()->tracks()), u"abc"_s);
        manager.undoRemoveTrack(); // only once
        QCOMPARE(ids(library.playlistTracks(id)), u"abc"_s);

        manager.removeTrack(2);
        manager.removeTrack(7);
        library.deletePlaylist(id);
        QSignalSpy failed(&manager, &PlaylistManager::failed);
        manager.undoRemoveTrack();
        QCOMPARE(failed.count(), 1);
    }

    void skipsWhatCannotBePlayed()
    {
        QTemporaryDir dir;
        writeSilence(dir.filePath(u"long.wav"_s), 60'000);
        FakeResolver resolver;
        resolver.unplayable = {u"x1"_s, u"x2"_s, u"x3"_s, u"x4"_s};
        resolver.urls[u"b"_s] = QUrl::fromLocalFile(dir.filePath(u"long.wav"_s));
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        NoProvider provider;
        Player player(&resolver);
        player.setResolveRetryDelay(1);
        AppContext app(&provider, &library, &player);
        TrackListModel list(&library);

        list.setTracks({track(u"x1"_s), track(u"x2"_s), track(u"b"_s)});
        app.play(&list, 0);
        QTRY_COMPARE(player.currentTrack().videoId, u"b"_s);
        QTRY_COMPARE(player.state(), Player::State::Playing);

        // Three in a row: it stops there, rather than run through the rest.
        list.setTracks({track(u"x1"_s), track(u"x2"_s), track(u"x3"_s), track(u"x4"_s), track(u"b"_s)});
        app.play(&list, 0);
        QTRY_COMPARE(player.currentTrack().videoId, u"x3"_s);
        QTest::qWait(200);
        QCOMPARE(player.currentTrack().videoId, u"x3"_s);
        QCOMPARE(player.state(), Player::State::Error);

        // Without the network, nothing is skipped: it waits for it.
        resolver.failures[u"x9"_s] = 100;
        list.setTracks({track(u"x9"_s), track(u"b"_s)});
        app.play(&list, 0);
        QTRY_COMPARE(player.state(), Player::State::Error);
        QTest::qWait(200);
        QCOMPARE(player.currentTrack().videoId, u"x9"_s);
    }

    void queueRepeatAndShuffle()
    {
        QTemporaryDir dir;
        writeSilence(dir.filePath(u"short.wav"_s), 600);
        writeSilence(dir.filePath(u"long.wav"_s), 60'000);
        FakeResolver resolver;
        resolver.urls[u"a"_s] = QUrl::fromLocalFile(dir.filePath(u"short.wav"_s));
        for (const QString &id : {u"b"_s, u"c"_s, u"d"_s}) {
            resolver.urls[id] = QUrl::fromLocalFile(dir.filePath(u"long.wav"_s));
        }
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        NoProvider provider;
        Player player(&resolver);
        AppContext app(&provider, &library, &player);
        QSignalSpy started(&player, &Player::trackStarted);
        TrackListModel list(&library);
        list.setTracks({track(u"a"_s), track(u"b"_s), track(u"c"_s), track(u"d"_s)});

        // Repeats until turned off, then moves on. Only the first time counts as
        // a play.
        QSignalSpy recorded(&library, &Library::historyChanged);
        app.setRepeatTrack(true);
        app.play(&list, 0);
        QTRY_COMPARE_WITH_TIMEOUT(started.count(), 3, 8000);
        QCOMPARE(player.currentTrack().videoId, u"a"_s);
        QCOMPARE(recorded.count(), 1);
        app.setRepeatTrack(false);
        QTRY_COMPARE_WITH_TIMEOUT(player.currentTrack().videoId, u"b"_s, 5000);
        QCOMPARE(app.queuePosition(), 1);
        QTRY_COMPARE(recorded.count(), 2);

        // Moving within the queue keeps it, shuffled or not.
        app.setShuffled(true);
        QCOMPARE(player.currentTrack().videoId, u"b"_s);
        QCOMPARE(app.queuePosition(), 0);
        const QString order = ids(app.queue()->tracks());
        QCOMPARE(order.size(), 4);
        app.play(app.queue(), 2);
        QCOMPARE(player.currentTrack().videoId, order.mid(2, 1));
        QCOMPARE(ids(app.queue()->tracks()), order);
        app.setShuffled(false);
        QCOMPARE(ids(app.queue()->tracks()), u"abcd"_s);
        QCOMPARE(app.queue()->trackAt(app.queuePosition())->videoId, player.currentTrack().videoId);

        // Play after a stop starts the track again.
        player.stop();
        app.playPause();
        QTRY_COMPARE(player.state(), Player::State::Playing);
        app.playPause();
        QTRY_COMPARE(player.state(), Player::State::Paused);
    }

    void catalogSearchKeepsTheLatest()
    {
        FakeCatalog provider;
        CatalogSearchModel model(&provider, CatalogItem::Kind::Album);
        model.search(u"old"_s);
        model.search(u"new"_s);
        QCOMPARE(model.query(), u"new"_s);
        QVERIFY(model.busy());
        provider.answerSearch(1);
        QTRY_VERIFY(!model.busy());
        provider.answerSearch(0); // late: must not replace the newer results
        QTest::qWait(50);
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.index(0).data(CatalogListModel::TitleRole).toString(), u"new"_s);
        QCOMPARE(model.index(0).data(CatalogListModel::KindRole).toString(), u"album"_s);
    }

    void albumAndArtistPages()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        FakeResolver resolver;
        Player player(&resolver);
        FakeCatalog provider;
        AppContext context(&provider, &library, &player);

        std::unique_ptr<AlbumDetails> album(context.album(u"MPREb_x"_s));
        QTRY_VERIFY(!album->busy());
        QCOMPARE(album->title(), u"Discovery"_s);
        QCOMPARE(album->artists(), u"Daft Punk"_s);
        QCOMPARE(album->tracks()->rowCount(), 2);
        // Played from the album: the queue is the album.
        context.play(album->tracks(), 1);
        QCOMPARE(player.currentTrack().videoId, u"b"_s);
        QCOMPARE(ids(context.queue()->tracks()), u"ab"_s);

        std::unique_ptr<ArtistDetails> artist(context.artist(u"UC1"_s));
        QTRY_VERIFY(!artist->busy());
        QCOMPARE(artist->name(), u"Daft Punk"_s);
        QCOMPARE(artist->topSongs()->rowCount(), 1);
        QCOMPARE(artist->shelves().size(), 1);
        const QVariantMap shelf = artist->shelves().first().toMap();
        QCOMPARE(shelf.value(u"title"_s).toString(), u"Albums"_s);
        QCOMPARE(qobject_cast<CatalogListModel *>(shelf.value(u"items"_s).value<QObject *>())->rowCount(), 1);
    }

    void songListAndTrackLinks()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        FakeResolver resolver;
        Player player(&resolver);
        FakeCatalog provider;
        AppContext context(&provider, &library, &player);

        std::unique_ptr<CatalogPlaylistDetails> songs(context.catalogPlaylist(u"VLx"_s));
        QTRY_VERIFY(!songs->busy());
        QCOMPARE(songs->title(), u"Presenting Daft Punk"_s);
        QCOMPARE(songs->author(), u"YouTube Music"_s);
        QCOMPARE(songs->tracks()->rowCount(), 2);

        // Album first, then each artist with a page; "Unlinked" has none.
        const QVariantList links = context.trackLinks(songs->tracks(), 0);
        QCOMPARE(links.size(), 2);
        QCOMPARE(links[0].toMap().value(u"kind"_s).toString(), u"album"_s);
        QCOMPARE(links[0].toMap().value(u"itemId"_s).toString(), u"MPREb_1"_s);
        QCOMPARE(links[0].toMap().value(u"title"_s).toString(), u"Discovery"_s);
        QCOMPARE(links[1].toMap().value(u"kind"_s).toString(), u"artist"_s);
        QCOMPARE(links[1].toMap().value(u"itemId"_s).toString(), u"UC1"_s);
        QVERIFY(context.trackLinks(songs->tracks(), 1).isEmpty());
        QVERIFY(context.trackLinks(songs->tracks(), 5).isEmpty());

        context.play(songs->tracks(), 0);
        QCOMPARE(context.currentTrackLinks().size(), 2);
    }

    void lyricsFollowTheSong()
    {
        struct FakeLyrics : LyricsProvider {
            QList<std::pair<QString, std::shared_ptr<QPromise<Result<Lyrics>>>>> asked;
            QFuture<Result<Lyrics>> lyrics(const Track &track) override
            {
                auto promise = std::make_shared<QPromise<Result<Lyrics>>>();
                promise->start();
                asked.append({track.videoId, promise});
                return promise->future();
            }
            void answer(int i, Result<Lyrics> lyrics)
            {
                asked[i].second->addResult(std::move(lyrics));
                asked[i].second->finish();
            }
        };
        FakeResolver resolver;
        Player player(&resolver);
        FakeLyrics provider;
        LyricsModel model(&provider, &player);
        Lyrics synced;
        synced.synced = {{0, u"one"_s}, {60'000, u"two"_s}};
        synced.source = u"LRCLIB"_s;

        // Not shown: nothing asked.
        player.play(::track(u"a"_s));
        QCOMPARE(provider.asked.size(), 0);
        QCOMPARE(model.status(), LyricsModel::Idle);

        model.setActive(true);
        QCOMPARE(provider.asked.size(), 1);
        QCOMPARE(model.status(), LyricsModel::Loading);
        provider.answer(0, synced);
        QTRY_COMPARE(model.status(), LyricsModel::Ready);
        QVERIFY(model.synced());
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.data(model.index(1), LyricsModel::TextRole).toString(), u"two"_s);
        QCOMPARE(model.data(model.index(1), LyricsModel::TimeRole).toLongLong(), 60'000);
        QCOMPARE(model.currentLine(), 0);
        // For the system's media controls, as LRC.
        QCOMPARE(model.text(), u"[00:00.00] one\n[01:00.00] two"_s);

        // Next song: the answer for it only, even if the old one comes late.
        player.play(::track(u"b"_s));
        player.play(::track(u"c"_s));
        QCOMPARE(provider.asked.size(), 3);
        Lyrics plain;
        plain.plain = u"la\nla la"_s;
        provider.answer(2, plain);
        provider.answer(1, synced);
        QTRY_COMPARE(model.status(), LyricsModel::Ready);
        QVERIFY(!model.synced());
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.data(model.index(1), LyricsModel::TimeRole).toLongLong(), -1);
        QCOMPARE(model.currentLine(), -1);
        QCOMPARE(model.text(), u"la\nla la"_s);

        // Back to a song seen: no one asked.
        player.play(::track(u"a"_s));
        QCOMPARE(provider.asked.size(), 3);
        QCOMPARE(model.status(), LyricsModel::Ready);
        QCOMPARE(model.rowCount(), 2);
        QVERIFY(model.synced());

        // None, and a failure that retry() asks again for.
        player.play(::track(u"d"_s));
        provider.answer(3, Lyrics{});
        QTRY_COMPARE(model.status(), LyricsModel::Unavailable);
        QCOMPARE(model.rowCount(), 0);
        player.play(::track(u"e"_s));
        provider.answer(4, fail(Error::Kind::Network, u"offline"_s));
        QTRY_COMPARE(model.status(), LyricsModel::Failed);
        model.retry();
        QCOMPARE(provider.asked.size(), 6);
        QCOMPARE(provider.asked.last().first, u"e"_s);
        QVERIFY(model.text().isEmpty());

        // Kept loaded for the media controls: asked though not shown.
        model.setActive(false);
        model.setKeepLoaded(true);
        player.play(::track(u"f"_s));
        QCOMPARE(provider.asked.size(), 7);
        QCOMPARE(provider.asked.last().first, u"f"_s);
    }

    void reordersPlaylists()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        PlaylistManager manager(&library);
        const auto id = library.createPlaylist(u"Mine"_s);
        TrackList songs;
        for (const QString &name : {u"c"_s, u"a"_s, u"d"_s, u"b"_s}) {
            songs.append(::track(name));
        }
        QVERIFY(library.addToPlaylist(*id, songs));
        manager.open(*id);
        TrackListModel *tracks = manager.openTracks();
        QCOMPARE(ids(library.playlistTracks(*id)), u"cadb"_s);

        // Dragged "c" down two rows, step by step: saved only when let go.
        QSignalSpy moved(tracks, &QAbstractItemModel::rowsMoved);
        manager.moveTrack(0, 1);
        manager.moveTrack(1, 2);
        QCOMPARE(moved.count(), 2);
        QCOMPARE(tracks->trackAt(2)->videoId, u"c"_s);
        QCOMPARE(ids(library.playlistTracks(*id)), u"cadb"_s);
        manager.finishMove();
        QCOMPARE(ids(library.playlistTracks(*id)), u"adcb"_s);
        // Back where it started: nothing to save.
        manager.moveTrack(0, 1);
        manager.moveTrack(1, 0);
        manager.finishMove();
        QCOMPARE(ids(library.playlistTracks(*id)), u"adcb"_s);
        manager.finishMove(); // a release without a drag

        QSignalSpy sorted(&manager, &PlaylistManager::sorted);
        manager.sortOpen(u"title"_s, true);
        QCOMPARE(sorted.count(), 1);
        QCOMPARE(ids(library.playlistTracks(*id)), u"dcba"_s);
        QCOMPARE(tracks->trackAt(0)->videoId, u"d"_s);
        manager.undoSort();
        QCOMPARE(ids(library.playlistTracks(*id)), u"adcb"_s);
        manager.undoSort(); // only once
        QCOMPARE(ids(library.playlistTracks(*id)), u"adcb"_s);

        // Already so sorted: no undo offered; unknown keys do nothing.
        manager.sortOpen(u"title"_s, false);
        manager.sortOpen(u"title"_s, false);
        manager.sortOpen(u"colour"_s, false);
        QCOMPARE(sorted.count(), 2);
        QCOMPARE(ids(library.playlistTracks(*id)), u"abcd"_s);
    }

    void findsLinksOfOldSongs()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        FakeResolver resolver;
        Player player(&resolver);
        FakeCatalog provider;
        AppContext context(&provider, &library, &player);
        // Saved by an older version: no links.
        for (const QString &id : {u"upload"_s, u"offline"_s, u"old"_s}) {
            library.setFavorite(::track(id), true);
        }
        context.playlists()->open(library.favoritesPlaylistId());
        TrackListModel *favorites = context.playlists()->openTracks();
        QCOMPARE(favorites->rowCount(), 3);
        // Saved in the same millisecond: in no set order.
        const auto row = [favorites](const QString &id) {
            for (int i = 0; i < favorites->rowCount(); ++i) {
                if (favorites->trackAt(i)->videoId == id) {
                    return i;
                }
            }
            return -1;
        };
        const int old = row(u"old"_s);
        const int upload = row(u"upload"_s);
        const int offline = row(u"offline"_s);
        QVERIFY(context.trackLinks(favorites, old).isEmpty());

        QSignalSpy found(&context, &AppContext::trackLinksFound);
        context.findTrackLinks(favorites, old);
        QTRY_COMPARE(found.count(), 1);
        QCOMPARE(found.first().first().toString(), u"old"_s);
        QCOMPARE(context.trackLinks(favorites, old).size(), 2);
        // Saved, for the next session.
        for (const Track &saved : library.favorites()) {
            if (saved.videoId == u"old"_s) {
                QCOMPARE(saved.albumId, u"MPREb_1"_s);
                QCOMPARE(saved.artistIds, QStringList{u"UC1"_s});
            }
        }

        // Once a session: also when there are none (an upload).
        context.findTrackLinks(favorites, old);
        context.findTrackLinks(favorites, upload);
        QTRY_COMPARE(found.count(), 2);
        context.findTrackLinks(favorites, upload);
        QCOMPARE(provider.trackRequests, 2);
        QVERIFY(context.trackLinks(favorites, upload).isEmpty());
        // A failure is tried again.
        context.findTrackLinks(favorites, offline);
        context.findTrackLinks(favorites, offline);
        QCOMPARE(provider.trackRequests, 4);
        QCOMPARE(found.count(), 2);
    }

    void savesPlaylistsToTheLibrary()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        FakeCatalog provider;
        CatalogPlaylistDetails playlist(&provider, &library, u"VLx"_s);
        QTRY_VERIFY(!playlist.busy());
        QCOMPARE(playlist.savedId(), 0);

        QSignalSpy saved(&playlist, &CatalogPlaylistDetails::savedIdChanged);
        const qint64 id = playlist.saveToLibrary();
        QVERIFY(id > 0);
        QCOMPARE(playlist.savedId(), id);
        QVERIFY(saved.count() >= 1);
        QCOMPARE(library.playlist(id)->name, u"Presenting Daft Punk"_s);
        QCOMPARE(library.playlistTracks(id).size(), 2);
        // Again: the same copy, not a second one.
        QCOMPARE(playlist.saveToLibrary(), id);
        QCOMPARE(library.playlists().size(), 1);

        library.deletePlaylist(id);
        QCOMPARE(playlist.savedId(), 0);
    }

    void updatingACopyCanBeUndone()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        FakeCatalog provider;
        const qint64 id = CatalogPlaylistDetails(&provider, &library, u"VLx"_s).saveToLibrary();
        QVERIFY(id > 0);
        QVERIFY(library.addToPlaylist(id, {track(u"mine"_s)})); // the user's own

        const auto ids = [&library, id] {
            QStringList result;
            for (const Track &t : library.playlistTracks(id)) {
                result.append(t.videoId);
            }
            return result;
        };
        // The service's list replaces the copy's, and "mine" with it: undo brings it back.
        provider.playlistTracks = TrackList{track(u"l"_s), track(u"m"_s), track(u"n"_s)};
        CatalogPlaylistDetails later(&provider, &library, u"VLx"_s);
        QTRY_VERIFY(!later.busy());
        QCOMPARE(later.saveToLibrary(), id);
        QCOMPARE(ids(), (QStringList{u"l"_s, u"m"_s, u"n"_s}));
        QVERIFY(later.undoable());
        QVERIFY(later.undoUpdate());
        QCOMPARE(ids(), (QStringList{u"l"_s, u"m"_s, u"mine"_s}));
        QVERIFY(!later.undoable());

        // Unchanged: no undo offered.
        provider.playlistTracks = TrackList{track(u"l"_s), track(u"m"_s), track(u"mine"_s)};
        CatalogPlaylistDetails same(&provider, &library, u"VLx"_s);
        QTRY_VERIFY(!same.busy());
        QCOMPARE(same.saveToLibrary(), id);
        QVERIFY(!same.undoable());

        // Empty, or only the start of a long list: the copy is left alone.
        provider.playlistTracks = TrackList{};
        CatalogPlaylistDetails empty(&provider, &library, u"VLx"_s);
        QTRY_VERIFY(!empty.busy());
        QCOMPARE(empty.saveToLibrary(), 0);
        provider.playlistTracks = TrackList{track(u"l"_s)};
        provider.playlistComplete = false;
        CatalogPlaylistDetails cut(&provider, &library, u"VLx"_s);
        QTRY_VERIFY(!cut.busy());
        QVERIFY(!cut.complete());
        QCOMPARE(cut.saveToLibrary(), 0);
        QCOMPARE(ids(), (QStringList{u"l"_s, u"m"_s, u"mine"_s}));
    }

    void nothingToSaveAfterAnError()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        NoProvider provider; // every playlist fails
        CatalogPlaylistDetails playlist(&provider, &library, u"VLx"_s);
        QTRY_VERIFY(!playlist.errorString().isEmpty());
        QCOMPARE(playlist.saveToLibrary(), 0);
        QVERIFY(library.playlists().isEmpty());
    }

    void albumErrorAndRetry()
    {
        FakeCatalog provider;
        provider.failAlbum = true;
        AlbumDetails album(&provider, nullptr, u"MPREb_x"_s);
        QTRY_COMPARE(album.errorString(), u"offline"_s);
        QVERIFY(!album.busy());
        provider.failAlbum = false;
        album.reload();
        QTRY_VERIFY(!album.busy());
        QVERIFY(album.errorString().isEmpty());
        QCOMPARE(album.tracks()->rowCount(), 2);
    }

    void mediaControls()
    {
        using Status = MediaControls::Status;
        QTemporaryDir dir;
        writeSilence(dir.filePath(u"long.wav"_s), 60'000);
        FakeResolver resolver;
        for (const QString &id : {u"a"_s, u"b"_s}) {
            resolver.urls[id] = QUrl::fromLocalFile(dir.filePath(u"long.wav"_s));
        }
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteLibrary library(db->get());
        NoProvider provider;
        Player player(&resolver);
        AppContext app(&provider, &library, &player);
        FakeControls controls;
        QNetworkAccessManager network;
        MediaControlsBridge bridge(&app, &controls, &network);
        TrackListModel list(&library);
        list.setTracks({track(u"a"_s), track(u"b"_s)});

        QVERIFY(!controls.shown.canGoPrevious);
        app.play(&list, 0);
        QTRY_COMPARE(controls.shown.status, Status::Playing);
        QCOMPARE(controls.shown.videoId, u"a"_s);
        QVERIFY(controls.shown.canGoNext);
        QVERIFY(controls.shown.canGoPrevious);

        // What the controls ask for, and what they show of it.
        Q_EMIT controls.shuffleRequested(true);
        QVERIFY(app.shuffled() && controls.shown.shuffled);
        Q_EMIT controls.shuffleRequested(false);
        Q_EMIT controls.repeatTrackRequested(true);
        QVERIFY(app.repeatTrack() && controls.shown.repeatTrack);
        Q_EMIT controls.repeatTrackRequested(false);
        Q_EMIT controls.volumeRequested(0.5);
        QTRY_COMPARE(controls.shown.volume, 0.5);
        Q_EMIT controls.volumeRequested(3.0);
        QTRY_COMPARE(controls.shown.volume, 1.0);
        QTRY_COMPARE(controls.shown.duration, 60'000);

        // Playing on is not worth an update; a jump is.
        const int updates = controls.updates;
        QTest::qWait(400);
        QCOMPARE(controls.updates, updates);
        Q_EMIT controls.seekRequested(30'000);
        QTRY_VERIFY(controls.shown.position >= 30'000);

        Q_EMIT controls.pauseRequested();
        QTRY_COMPARE(controls.shown.status, Status::Paused);
        Q_EMIT controls.pauseRequested();
        QCOMPARE(player.state(), Player::State::Paused);
        Q_EMIT controls.playRequested();
        QTRY_COMPARE(controls.shown.status, Status::Playing);

        // Paused, the connection drops, and "play" comes while it reloads.
        Q_EMIT controls.pauseRequested();
        QTRY_COMPARE(player.state(), Player::State::Paused);
        resolver.manual = true;
        for (QMediaPlayer *media : player.findChildren<QMediaPlayer *>()) {
            if (media->mediaStatus() != QMediaPlayer::NoMedia && media->source().isValid() && media->position() > 0) {
                Q_EMIT media->errorOccurred(QMediaPlayer::NetworkError, u"connection lost"_s);
                break;
            }
        }
        QTRY_COMPARE(controls.shown.status, Status::Loading);
        Q_EMIT controls.playRequested();
        Q_EMIT controls.playRequested(); // twice: still no pause
        resolver.manual = false;
        resolver.answer();
        QTRY_COMPARE(controls.shown.status, Status::Playing);
        QTest::qWait(200);
        QCOMPARE(player.state(), Player::State::Playing);

        Q_EMIT controls.nextRequested();
        QTRY_COMPARE(controls.shown.status, Status::Playing);
        QCOMPARE(player.currentTrack().videoId, u"b"_s);
        QVERIFY(!controls.shown.canGoNext);

        Q_EMIT controls.stopRequested();
        QCOMPARE(controls.shown.status, Status::Stopped);
    }

    void showsTextAsWritten()
    {
        // From a lyric or a title: would load an image from anywhere, shown as HTML.
        const QString text = u"<b>x</b><img src=\"https://example.com/p.png\"> &lt;i&gt;"_s;
        QVERIFY(Qt::mightBeRichText(text));
        const QString shown = AppContext::plain(text);
        QVERIFY(!Qt::mightBeRichText(shown));
        QCOMPARE(QString(shown).remove(QChar(0x2060)), text); // looks the same
        QCOMPARE(AppContext::plain(u"Simon & Garfunkel"_s), u"Simon & Garfunkel"_s);
    }

    void speaksOnlyEnglish()
    {
        struct Portuguese : QTranslator {
            QString translate(const char *, const char *sourceText, const char *, int) const override
            {
                return QByteArrayView(sourceText) == "About" ? u"Sobre"_s : QString();
            }
            bool isEmpty() const override
            {
                return false;
            }
        };
        Portuguese before;
        QCoreApplication::installTranslator(&before);
        QCOMPARE(QCoreApplication::translate("Kirigami", "About"), u"Sobre"_s);
        {
            EnglishOnly english;
            QCOMPARE(QCoreApplication::translate("Kirigami", "About"), u"About"_s);
            // A library loaded later puts its own on top: English still.
            Portuguese after;
            QCoreApplication::installTranslator(&after);
            QCOMPARE(QCoreApplication::translate("Kirigami", "About"), u"About"_s);
            QCOMPARE(QCoreApplication::translate("Kirigami", "%n songs", nullptr, 3), u"3 songs"_s);
            QCoreApplication::removeTranslator(&after);
        }
        QCOMPARE(QCoreApplication::translate("Kirigami", "About"), u"Sobre"_s);
        QCoreApplication::removeTranslator(&before);
    }

    void keepsSettings()
    {
        auto db = Storage::Database::open(u":memory:"_s);
        QVERIFY(db.has_value());
        Storage::SqliteKeyValueStore store(db->get());
        {
            Settings settings(&store);
            QCOMPARE(settings.audioCacheTracks(), Settings::DefaultAudioCacheTracks);
            QSignalSpy changed(&settings, &Settings::audioCacheTracksChanged);
            settings.setAudioCacheTracks(50);
            settings.setAudioCacheTracks(50);
            QCOMPARE(changed.count(), 1);
            settings.setAudioCacheTracks(100'000);
            QCOMPARE(settings.audioCacheTracks(), Settings::MaxAudioCacheTracks);
            settings.setAudioCacheTracks(0); // none: a choice, not "unset"
        }
        QCOMPARE(Settings(&store).audioCacheTracks(), 0);
        {
            Settings settings(&store);
            QVERIFY(!settings.offlineUnmeteredOnly()); // as before there was a choice
            QSignalSpy changed(&settings, &Settings::offlineUnmeteredOnlyChanged);
            settings.setOfflineUnmeteredOnly(true);
            QCOMPARE(changed.count(), 1);
        }
        QVERIFY(Settings(&store).offlineUnmeteredOnly());
        {
            Settings settings(&store);
            QCOMPARE(settings.audioQuality(), StreamManifest::Quality::High);
            QSignalSpy changed(&settings, &Settings::audioQualityChanged);
            settings.setLowAudioQuality(true);
            settings.setLowAudioQuality(true);
            QCOMPARE(changed.count(), 1);
        }
        QCOMPARE(Settings(&store).audioQuality(), StreamManifest::Quality::Low);
        store.setValue(u"audio.quality"_s, u"best"_s);
        QCOMPARE(Settings(&store).audioQuality(), StreamManifest::Quality::High);
        store.setValue(u"audioCache.tracks"_s, u"junk"_s);
        QCOMPARE(Settings(&store).audioCacheTracks(), Settings::DefaultAudioCacheTracks);
    }

    void runsOnce()
    {
        QTemporaryDir dir;
        const QString name = u"darkmusic-test-"_s + QString::number(QCoreApplication::applicationPid());
        SingleInstance first(dir.path(), name);
        QVERIFY(first.acquire());
        QSignalSpy activated(&first, &SingleInstance::activationRequested);

        // A second copy: it quits, and the first one shows itself.
        SingleInstance second(dir.path(), name);
        QVERIFY(!second.acquire());
        QTRY_COMPARE(activated.count(), 1);
    }

    void asksBeforeTakingTheLock()
    {
        // The first copy got no lock (the disk was full); the second gets it,
        // now that there is room, but the first one still answers.
        QTemporaryDir dir;
        const QString name = u"darkmusic-test-nolock-"_s + QString::number(QCoreApplication::applicationPid());
        QVERIFY(QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::ExeOwner));
        if (QFileInfo(dir.path()).isWritable()) {
            QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            QSKIP("Permissions do not apply (root, as in package builds): the first copy would get the lock");
        }
        SingleInstance first(dir.path(), name);
        QVERIFY(first.acquire());
        QSignalSpy activated(&first, &SingleInstance::activationRequested);
        QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

        SingleInstance second(dir.path(), name);
        QVERIFY(!second.acquire());
        QTRY_COMPARE(activated.count(), 1);
        QVERIFY(!QFile::exists(dir.filePath(u"instance.lock"_s))); // let go again
    }

    void runsWithoutALockItCannotWrite()
    {
        // A full disk, or no permission: quitting without a word would leave
        // the user no way to free the space.
        QTemporaryDir dir;
        QVERIFY(QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::ExeOwner));
        if (QFileInfo(dir.path()).isWritable()) {
            QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            QSKIP("Permissions do not apply (root, as in package builds)");
        }
        SingleInstance instance(dir.path(), u"darkmusic-test-readonly-"_s + QString::number(QCoreApplication::applicationPid()));
        QVERIFY(instance.acquire());
        QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }

    void takesOverTheLockOfAKilledCopy()
    {
        // Killed, a copy leaves its lock. In a PID namespace the id in it can be
        // the new copy's own, which QLockFile takes for a running one.
        QTemporaryDir dir;
        QFile lock(dir.filePath(u"instance.lock"_s));
        QVERIFY(lock.open(QIODevice::WriteOnly));
        lock.write(QByteArray::number(QCoreApplication::applicationPid()) + '\n' + QCoreApplication::applicationName().toUtf8() + '\n'
                   + QSysInfo::machineHostName().toUtf8() + '\n');
        lock.close();
        SingleInstance instance(dir.path(), u"darkmusic-test-killed-"_s + QString::number(QCoreApplication::applicationPid()));
        QVERIFY(instance.acquire());
    }
};

QTEST_GUILESS_MAIN(AppTest)
#include "app_test.moc"
