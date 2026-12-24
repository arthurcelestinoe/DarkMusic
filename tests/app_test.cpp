// What the UI does with playlists and the queue, on an in-memory library.

#include "FakeAudio.h"
#include "app/AppContext.h"
#include "app/MediaControlsBridge.h"
#include "app/PlaylistManager.h"
#include "storage/Database.h"
#include "storage/SqliteLibrary.h"

#include <QNetworkAccessManager>
#include <QPromise>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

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
    QFuture<Result<TrackList>> playlistTracks(const QString &) override
    {
        return QtFuture::makeReadyValueFuture(Result<TrackList>(fail(Error::Kind::Network, u"offline"_s)));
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
        album.tracks = {track(u"a"_s), track(u"b"_s)};
        return QtFuture::makeReadyValueFuture(Result<Album>(album));
    }
    QFuture<Result<Artist>> artist(const QString &id) override
    {
        Artist artist;
        artist.id = id;
        artist.name = u"Daft Punk"_s;
        artist.topSongs = {track(u"t"_s)};
        CatalogItem item;
        item.id = u"MPREb_1"_s;
        artist.shelves = {Shelf{u"Albums"_s, {item}}};
        return QtFuture::makeReadyValueFuture(Result<Artist>(artist));
    }
    QFuture<Result<TrackList>> playlistTracks(const QString &) override
    {
        Track linked = track(u"l"_s);
        linked.artists = {u"Daft Punk"_s, u"Unlinked"_s};
        linked.artistIds = {u"UC1"_s, QString()};
        linked.album = u"Discovery"_s;
        linked.albumId = u"MPREb_1"_s;
        return QtFuture::makeReadyValueFuture(Result<TrackList>(TrackList{linked, track(u"m"_s)}));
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

        std::unique_ptr<SongListDetails> songs(context.songs(u"VLx"_s));
        QTRY_VERIFY(!songs->busy());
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

        app.play(&list, 0);
        QTRY_COMPARE(controls.shown.status, Status::Playing);
        QVERIFY(controls.shown.canGoNext);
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

        Q_EMIT controls.nextRequested();
        QTRY_COMPARE(controls.shown.status, Status::Playing);
        QCOMPARE(player.currentTrack().videoId, u"b"_s);
        QVERIFY(!controls.shown.canGoNext);

        Q_EMIT controls.stopRequested();
        QCOMPARE(controls.shown.status, Status::Stopped);
    }
};

QTEST_GUILESS_MAIN(AppTest)
#include "app_test.moc"
