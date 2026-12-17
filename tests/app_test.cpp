// What the UI does with playlists and the queue, on an in-memory library.

#include "FakeAudio.h"
#include "app/AppContext.h"
#include "app/MediaControlsBridge.h"
#include "app/PlaylistManager.h"
#include "storage/Database.h"
#include "storage/SqliteLibrary.h"

#include <QNetworkAccessManager>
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
