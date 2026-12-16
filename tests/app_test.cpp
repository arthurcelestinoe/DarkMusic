// What the UI does with playlists, on an in-memory library.

#include "app/PlaylistManager.h"
#include "storage/Database.h"
#include "storage/SqliteLibrary.h"

#include <QSignalSpy>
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
};

QTEST_GUILESS_MAIN(AppTest)
#include "app_test.moc"
