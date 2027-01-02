// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// Backend-independent logic.

#include "core/HomeFeed.h"
#include "core/Lyrics.h"
#include "core/MusicProvider.h"
#include "core/PlayQueue.h"
#include "core/BackupFile.h"
#include "core/PlaylistFile.h"

#include <QElapsedTimer>
#include <QFile>
#include <QPromise>
#include <QTemporaryDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QTimeZone>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using namespace Qt::StringLiterals;
using namespace DarkMusic;

namespace
{
TrackList tracks(const QString &ids)
{
    TrackList result;
    for (const QChar c : ids) {
        Track t;
        t.videoId = QString(c);
        result.append(t);
    }
    return result;
}

//! The whole play order, from the current position on.
QString playOrder(PlayQueue &queue)
{
    QString result;
    do {
        result += queue.current()->videoId;
    } while (queue.next());
    return result;
}

//! Only the home page, answered when told to.
class FakeHome : public MusicProvider
{
public:
    QList<std::shared_ptr<QPromise<Result<QList<Shelf>>>>> asked;

    QFuture<Result<QList<Shelf>>> home() override
    {
        auto promise = std::make_shared<QPromise<Result<QList<Shelf>>>>();
        promise->start();
        asked.append(promise);
        return promise->future();
    }
    void answer(int i, Result<QList<Shelf>> home)
    {
        asked[i]->addResult(std::move(home));
        asked[i]->finish();
    }

    QFuture<Result<TrackList>> searchSongs(const QString &) override { return offline<TrackList>(); }
    QFuture<Result<CatalogItemList>> searchCatalog(const QString &, CatalogItem::Kind) override { return offline<CatalogItemList>(); }
    QFuture<Result<Album>> album(const QString &) override { return offline<Album>(); }
    QFuture<Result<Artist>> artist(const QString &) override { return offline<Artist>(); }
    QFuture<Result<CatalogPlaylist>> playlist(const QString &) override { return offline<CatalogPlaylist>(); }
    QFuture<Result<Track>> track(const QString &) override { return offline<Track>(); }

private:
    template<typename T>
    static QFuture<Result<T>> offline()
    {
        return QtFuture::makeReadyValueFuture(Result<T>(fail(Error::Kind::Network, u"offline"_s)));
    }
};

QList<Shelf> homeShelves(const QString &title)
{
    Track song;
    song.videoId = u"dQw4w9WgXcQ"_s;
    song.title = u"Song"_s;
    song.artists = {u"Artist"_s};
    CatalogItem album{.kind = CatalogItem::Kind::Album,
                      .id = u"MPREb_1"_s,
                      .title = u"Album"_s,
                      .subtitle = u"Album · Artist"_s,
                      .thumbnail = QUrl(u"https://example.com/a.jpg"_s)};
    return {Shelf{title, {album}, {}}, Shelf{u"Songs"_s, {}, {song}}};
}
}

class CoreTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void homeFeedKeepsACopy()
    {
        QTemporaryDir dir;
        const QString cache = dir.filePath(u"home/home.json"_s);
        FakeHome provider;
        {
            HomeFeed feed(&provider, cache);
            QSignalSpy changed(&feed, &HomeFeed::changed);
            feed.load(); // nothing saved: fetched
            QCOMPARE(provider.asked.size(), 1);
            QVERIFY(feed.loading());
            provider.answer(0, homeShelves(u"New releases"_s));
            QTRY_VERIFY(!feed.loading());
            QCOMPARE(feed.shelves().size(), 2);
            QCOMPARE(feed.shelves().first().items.first().id, u"MPREb_1"_s);
            QVERIFY(feed.fetchedAt().isValid());
            QVERIFY(feed.errorString().isEmpty());
            QVERIFY(QFile::exists(cache));
        }

        // Next time: the copy at once, and no fetch while it is recent.
        {
            HomeFeed feed(&provider, cache);
            feed.load();
            QCOMPARE(provider.asked.size(), 1);
            QCOMPARE(feed.shelves().size(), 2);
            QCOMPARE(feed.shelves().last().tracks.first().title, u"Song"_s);
            QCOMPARE(feed.shelves().first().items.first().thumbnail, QUrl(u"https://example.com/a.jpg"_s));

            // Asked for: fetched; failing, the copy stays.
            feed.refresh();
            provider.answer(1, fail(Error::Kind::Network, u"offline"_s));
            QTRY_VERIFY(!feed.loading());
            QCOMPARE(feed.shelves().size(), 2);
            QCOMPARE(feed.errorString(), u"offline"_s);
            // A new one replaces it; an answer overtaken comes to nothing.
            feed.refresh();
            feed.refresh();
            provider.answer(3, homeShelves(u"Newer"_s));
            provider.answer(2, homeShelves(u"Older"_s));
            QTRY_COMPARE(feed.shelves().first().title, u"Newer"_s);
            QVERIFY(feed.errorString().isEmpty());
        }

        // An old copy: shown, and fetched again.
        HomeFeed::Saved old{homeShelves(u"Old"_s), QDateTime::currentDateTimeUtc().addSecs(-HomeFeed::MaxAgeSeconds - 60)};
        {
            QFile file(cache);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(HomeFeed::toJson(old));
        }
        HomeFeed feed(&provider, cache);
        feed.load();
        QCOMPARE(feed.shelves().first().title, u"Old"_s);
        QCOMPARE(provider.asked.size(), 5);
        QVERIFY(feed.loading());
    }

    void homeFeedFileIsChecked()
    {
        QVERIFY(!HomeFeed::fromJson("{}"));
        QVERIFY(!HomeFeed::fromJson(R"({"format": "darkmusic.home", "version": 2})"));
        QJsonObject doc = QJsonDocument::fromJson(HomeFeed::toJson({homeShelves(u"A"_s), QDateTime::currentDateTimeUtc()})).object();
        QJsonArray shelves = doc[u"shelves"_s].toArray();
        QJsonObject shelf = shelves.at(0).toObject();
        shelf[u"items"_s] = QJsonArray{
            QJsonObject{{u"kind"_s, u"album"_s}, {u"id"_s, u"../x"_s}, {u"title"_s, u"Bad id"_s}},
            QJsonObject{{u"kind"_s, u"video"_s}, {u"id"_s, u"abc"_s}, {u"title"_s, u"Unknown kind"_s}},
            QJsonObject{{u"kind"_s, u"playlist"_s}, {u"id"_s, u"VLx"_s}, {u"title"_s, u"Fine"_s}, {u"thumbnail"_s, u"file:///etc/passwd"_s}},
        };
        shelves[0] = shelf;
        doc[u"shelves"_s] = shelves;
        const auto read = HomeFeed::fromJson(QJsonDocument(doc).toJson());
        QVERIFY(read);
        QCOMPARE(read->shelves.first().items.size(), 1);
        QVERIFY(read->shelves.first().items.first().thumbnail.isEmpty());
    }

    void playlistFileRoundTrip()
    {
        Track a;
        a.videoId = u"dQw4w9WgXcQ"_s;
        a.title = u"Song"_s;
        a.artists = {u"One"_s, u"Two"_s};
        a.artistIds = {u"UC1"_s, QString()};
        a.album = u"Album"_s;
        a.albumId = u"MPREb_1"_s;
        a.durationSeconds = 213;
        a.thumbnail = QUrl(u"https://i.ytimg.com/x.jpg"_s);
        Track b;
        b.videoId = u"b"_s;
        b.title = u"Other"_s;
        const QDateTime added = QDateTime::fromMSecsSinceEpoch(1'767'225'600'123, QTimeZone::UTC);
        const PlaylistData playlist{u"Mine"_s, u"For the road"_s, {{a, added}, {b, {}}}};

        const auto read = PlaylistFile::read(PlaylistFile::write(playlist));
        QVERIFY(read);
        QCOMPARE(read->skipped, 0);
        QCOMPARE(read->playlist.name, u"Mine"_s);
        QCOMPARE(read->playlist.description, u"For the road"_s);
        QCOMPARE(read->playlist.entries.size(), 2);
        const Track &back = read->playlist.entries.first().track;
        QCOMPARE(back.videoId, a.videoId);
        QCOMPARE(back.title, a.title);
        QCOMPARE(back.artists, a.artists);
        QCOMPARE(back.artistIds, a.artistIds);
        QCOMPARE(back.album, a.album);
        QCOMPARE(back.albumId, a.albumId);
        QCOMPARE(back.durationSeconds, 213);
        QCOMPARE(back.thumbnail, a.thumbnail);
        QCOMPARE(read->playlist.entries.first().addedAt, added);
        QVERIFY(!read->playlist.entries.last().addedAt.isValid());
        QVERIFY(read->playlist.entries.last().track.album.isEmpty());
    }

    void backupFileRoundTrip()
    {
        const auto song = [](const QString &id) {
            Track t;
            t.videoId = id;
            t.title = u"Title "_s + id;
            t.artists = {u"A"_s};
            t.artistIds = {u"UC1"_s};
            return t;
        };
        const QDateTime at = QDateTime::fromMSecsSinceEpoch(1'000'000, QTimeZone::UTC);
        LibraryBackup backup;
        backup.favorites = {{song(u"a"_s), at}, {song(u"b"_s), {}}};
        backup.favoritesOffline = true;
        SavedPlaylist playlist;
        playlist.data = {u"Mine"_s, u"D"_s, {{song(u"a"_s), at}, {song(u"c"_s), at}}};
        playlist.remoteId = u"PL123"_s;
        playlist.offline = true;
        playlist.createdAt = at;
        playlist.updatedAt = at.addSecs(60);
        backup.playlists = {playlist};
        backup.history = {{song(u"a"_s), at}, {song(u"d"_s), at.addSecs(1)}};
        backup.settings = {{u"audio.quality"_s, u"low"_s}};

        const QByteArray file = BackupFile::write(backup, u"0.2.0"_s);
        // Each song once, however many places it is in.
        QCOMPARE(QJsonDocument::fromJson(file).object().value(u"tracks"_s).toArray().size(), 4);
        const auto read = BackupFile::read(file);
        QVERIFY(read);
        QCOMPARE(read->skipped, 0);
        QVERIFY(read->createdAt.isValid());
        const LibraryBackup &back = read->backup;
        QCOMPARE(back.favorites.size(), 2);
        QCOMPARE(back.favorites.first().addedAt, at);
        QCOMPARE(back.favorites.first().track.artistIds, QStringList{u"UC1"_s});
        QVERIFY(back.favoritesOffline);
        QCOMPARE(back.playlists.size(), 1);
        QCOMPARE(back.playlists.first().data.name, u"Mine"_s);
        QCOMPARE(back.playlists.first().data.entries.last().track.title, u"Title c"_s);
        QCOMPARE(back.playlists.first().remoteId, u"PL123"_s);
        QVERIFY(back.playlists.first().offline);
        QCOMPARE(back.playlists.first().updatedAt, at.addSecs(60));
        QCOMPARE(back.history.size(), 2);
        QCOMPARE(back.history.last().track.videoId, u"d"_s);
        QCOMPARE(back.settings.value(u"audio.quality"_s), u"low"_s);
    }

    void backupFileRefusesWhatItCannotTrust()
    {
        QCOMPARE(BackupFile::read("{}").error().kind, Error::Kind::Parse);
        QCOMPARE(BackupFile::read(R"({"format": "darkmusic.playlist", "version": 1})").error().kind, Error::Kind::Parse);
        QCOMPARE(BackupFile::read(R"({"format": "darkmusic.backup", "version": 2})").error().kind, Error::Kind::Unsupported);
        const auto read = BackupFile::read(R"({"format": "darkmusic.backup", "version": 1,
            "tracks": [{"videoId": "a", "title": "A"}, {"videoId": "bad id", "title": "B"}],
            "favorites": {"entries": [{"videoId": "a"}, {"videoId": "a"}, {"videoId": "missing"}]},
            "playlists": [{"name": "", "entries": []},
                          {"name": "One", "remoteId": "PL1", "entries": [{"videoId": "a"}, {"videoId": "bad id"}]},
                          {"name": "Two", "remoteId": "PL1", "entries": []},
                          {"name": "Three", "remoteId": "../x"}],
            "history": [{"videoId": "a", "playedAt": "2026-01-01T00:00:00Z"}, {"videoId": "a"}],
            "settings": {"audio.quality": "low", "x": 5}})");
        QVERIFY(read);
        const LibraryBackup &backup = read->backup;
        QCOMPARE(backup.favorites.size(), 1); // once, and only songs it has
        QCOMPARE(backup.playlists.size(), 3);
        QCOMPARE(backup.playlists.at(0).data.entries.size(), 1);
        QCOMPARE(backup.playlists.at(0).remoteId, u"PL1"_s);
        QVERIFY(backup.playlists.at(1).remoteId.isEmpty()); // PL1 again
        QVERIFY(backup.playlists.at(2).remoteId.isEmpty());
        QCOMPARE(backup.history.size(), 1); // a play needs a date
        QCOMPARE(backup.settings.size(), 1);
        // The bad song, the missing favourite, the nameless playlist, its bad
        // entry, and the play without a date.
        QCOMPARE(read->skipped, 5);
    }

    void playlistFileRefusesWhatItCannotTrust()
    {
        const auto file = [](const QJsonObject &changes, const QJsonArray &tracks = {}) {
            QJsonObject json{{u"format"_s, u"darkmusic.playlist"_s}, {u"version"_s, 1}, {u"name"_s, u"N"_s}, {u"tracks"_s, tracks}};
            for (auto it = changes.begin(); it != changes.end(); ++it) {
                json.insert(it.key(), it.value());
            }
            return QJsonDocument(json).toJson();
        };
        QVERIFY(PlaylistFile::read(file({})));
        QCOMPARE(PlaylistFile::read("not json").error().kind, Error::Kind::Parse);
        QCOMPARE(PlaylistFile::read("[]").error().kind, Error::Kind::Parse);
        QCOMPARE(PlaylistFile::read(file({{u"format"_s, u"other"_s}})).error().kind, Error::Kind::Parse);
        QCOMPARE(PlaylistFile::read(file({{u"version"_s, 0}})).error().kind, Error::Kind::Parse);
        QCOMPARE(PlaylistFile::read(file({{u"version"_s, 2}})).error().kind, Error::Kind::Unsupported);
        QCOMPARE(PlaylistFile::read(QByteArray(PlaylistFile::MaxBytes + 1, ' ')).error().kind, Error::Kind::Parse);

        const QJsonArray tracks{
            QJsonObject{{u"videoId"_s, u"../../etc"_s}, {u"title"_s, u"Bad id"_s}},
            QJsonObject{{u"videoId"_s, u"ok"_s}},                       // no title
            u"not an object"_s,
            QJsonObject{{u"videoId"_s, u"good"_s},
                        {u"title"_s, u"  Two\nlines\u0007  "_s},
                        {u"artists"_s, QJsonArray{QJsonObject{{u"name"_s, u"A"_s}, {u"id"_s, u"no spaces allowed"_s}}, u"x"_s}},
                        {u"thumbnail"_s, u"file:///home/user/secret.png"_s},
                        {u"duration"_s, -5},
                        {u"addedAt"_s, u"yesterday"_s}},
        };
        const auto read = PlaylistFile::read(file({{u"name"_s, u"\u0000Evil\r\nname"_s}}, tracks));
        QVERIFY(read);
        QCOMPARE(read->skipped, 3);
        QCOMPARE(read->playlist.name, u"Evil name"_s);
        QCOMPARE(read->playlist.entries.size(), 1);
        const Track &track = read->playlist.entries.first().track;
        QCOMPARE(track.title, u"Two lines"_s);
        QCOMPARE(track.artists, QStringList{u"A"_s});
        QCOMPARE(track.artistIds, QStringList{QString()});
        QVERIFY(track.thumbnail.isEmpty());
        QCOMPARE(track.durationSeconds, 0);
        QVERIFY(!read->playlist.entries.first().addedAt.isValid());
    }

    void emptyQueue()
    {
        PlayQueue queue;
        QVERIFY(queue.isEmpty());
        QVERIFY(!queue.current());
        QVERIFY(!queue.next());
        QVERIFY(!queue.previous());
        queue.start({}, 0, true);
        QVERIFY(!queue.current());
        QCOMPARE(queue.position(), -1);
    }

    void upcomingIsWhatNextPlays()
    {
        PlayQueue queue;
        QVERIFY(!queue.upcoming());
        QRandomGenerator random(7);
        queue.start(tracks(u"abcdef"_s), 2, true, &random);
        while (const Track *upcoming = queue.upcoming()) {
            const QString expected = upcoming->videoId;
            QVERIFY(queue.next());
            QCOMPARE(queue.current()->videoId, expected);
        }
        QVERIFY(!queue.hasNext());
    }

    void shuffleWhilePlaying()
    {
        PlayQueue queue;
        QRandomGenerator random(7);
        queue.start(tracks(u"abcdef"_s), 2, false);
        queue.setShuffled(true, &random);
        QVERIFY(queue.isShuffled());
        QCOMPARE(queue.current()->videoId, u"c"_s); // keeps playing
        QCOMPARE(queue.position(), 0);
        QString order = playOrder(queue);
        std::ranges::sort(order);
        QCOMPARE(order, u"abcdef"_s); // and all the others follow

        QVERIFY(queue.jumpTo(3));
        const QString current = queue.current()->videoId;
        queue.setShuffled(false);
        QCOMPARE(queue.current()->videoId, current);
        QCOMPARE(queue.position(), u"abcdef"_s.indexOf(current));

        PlayQueue empty;
        empty.setShuffled(true);
        QVERIFY(!empty.current());
    }

    void jumpAndList()
    {
        PlayQueue queue;
        QRandomGenerator random(7);
        queue.start(tracks(u"abcdef"_s), 0, true, &random);
        const TrackList order = queue.inPlayOrder();
        QCOMPARE(order.size(), 6);
        for (int i : {4, 1, 5}) {
            QVERIFY(queue.jumpTo(i));
            QCOMPARE(queue.current()->videoId, order.at(i).videoId);
        }
        QVERIFY(!queue.jumpTo(6));
        QVERIFY(!queue.jumpTo(-1));
        QCOMPARE(queue.position(), 5);
    }

    void straightOrder()
    {
        PlayQueue queue;
        queue.start(tracks(u"abcd"_s), 1, false);
        QCOMPARE(queue.current()->videoId, u"b"_s);
        QVERIFY(queue.hasPrevious());
        QVERIFY(queue.previous());
        QCOMPARE(queue.current()->videoId, u"a"_s);
        QVERIFY(!queue.previous());
        QCOMPARE(playOrder(queue), u"abcd"_s);
        QVERIFY(!queue.hasNext());
        QCOMPARE(queue.current()->videoId, u"d"_s); // stays on the last

        queue.start(tracks(u"ab"_s), 7, false); // out of range clamps
        QCOMPARE(queue.current()->videoId, u"b"_s);
    }

    void shuffleKeepsChosenFirstAndPlaysAllOnce()
    {
        QRandomGenerator random(42);
        for (int round = 0; round < 20; ++round) {
            PlayQueue queue;
            queue.start(tracks(u"abcdefgh"_s), 3, true, &random);
            QVERIFY(queue.isShuffled());
            QVERIFY(!queue.hasPrevious());
            QString order = playOrder(queue);
            QCOMPARE(order.front(), u'd');
            std::sort(order.begin(), order.end());
            QCOMPARE(order, u"abcdefgh"_s);
        }
    }

    void shuffleVaries()
    {
        QRandomGenerator random(7);
        QSet<QString> orders;
        for (int round = 0; round < 10; ++round) {
            PlayQueue queue;
            queue.start(tracks(u"abcdefgh"_s), -1, true, &random);
            orders.insert(playOrder(queue));
        }
        QVERIFY(orders.size() > 5);
    }

    void parsesLrc()
    {
        const QList<LyricLine> lines = parseLrc(u"[ar:Daft Punk]\n"
                                                "[00:30.64] First line of the song\r\n"
                                                "[00:35.1]Second line\n"
                                                "\n"
                                                "[01:02:345][00:10] Twice\n"
                                                "[02:00]\n"
                                                "no time here\n"_s);
        QCOMPARE(lines.size(), 5);
        QCOMPARE(lines[0], (LyricLine{10'000, u"Twice"_s}));
        QCOMPARE(lines[1], (LyricLine{30'640, u"First line of the song"_s}));
        QCOMPARE(lines[2], (LyricLine{35'100, u"Second line"_s}));
        QCOMPARE(lines[3], (LyricLine{62'345, u"Twice"_s}));
        // An empty timed line is a pause: kept, to leave the last words.
        QCOMPARE(lines[4], (LyricLine{120'000, QString()}));
        QVERIFY(parseLrc(u"plain words\nonly"_s).isEmpty());
    }

    void boundsMadeUpLrc()
    {
        // Each time of a line once copied its words: 20,000 times took
        // gigabytes and aborted the app. Far more times than a song has: skipped.
        QString many;
        for (int i = 0; i < 20'000; ++i) {
            many += u"[0:01]"_s;
        }
        QElapsedTimer timer;
        timer.start();
        QVERIFY(parseLrc(QString(many + u"words"_s)).isEmpty());
        QVERIFY(timer.elapsed() < 1000);

        QString times;
        for (int i = 0; i < 100; ++i) {
            times += u"[0:01]"_s;
        }
        const QString words(10'000, u'x');
        QString lrc;
        for (int i = 0; i < 101; ++i) {
            lrc += times + words + u'\n';
        }
        const QList<LyricLine> lines = parseLrc(lrc);
        QCOMPARE(lines.size(), 10'000); // at most
        QVERIFY(lines.first().text == words);
        // One copy of the words per line, not per time.
        QVERIFY(lines[0].text.constData() == lines[99].text.constData());

        // Minutes too large to count in milliseconds: not a time.
        QVERIFY(parseLrc(u"[99999999999999999:00] words"_s).isEmpty());
    }

    void findsTheLineSung()
    {
        const QList<LyricLine> lines{{1000, u"a"_s}, {2000, u"b"_s}, {2000, u"b2"_s}, {5000, u"c"_s}};
        QCOMPARE(lineAt(lines, 0), -1);
        QCOMPARE(lineAt(lines, 999), -1);
        QCOMPARE(lineAt(lines, 1000), 0);
        QCOMPARE(lineAt(lines, 2500), 2);
        QCOMPARE(lineAt(lines, 99'000), 3);
        QCOMPARE(lineAt({}, 1000), -1);
    }

    void fallsBackForLyrics()
    {
        struct Fake : LyricsProvider {
            std::optional<Result<Lyrics>> answer;
            int asked = 0;
            QFuture<Result<Lyrics>> lyrics(const Track &) override
            {
                ++asked;
                return QtFuture::makeReadyValueFuture(*answer);
            }
        };
        Lyrics synced;
        synced.synced = {{0, u"la"_s}};
        Lyrics plain;
        plain.plain = u"la la"_s;
        Lyrics instrumental;
        instrumental.instrumental = true;
        const Result<Lyrics> offline = fail(Error::Kind::Network, u"offline"_s);

        const auto ask = [](LyricsProvider &provider) -> Result<Lyrics> {
            auto future = provider.lyrics(Track{});
            if (!QTest::qWaitFor([&] {
                    return future.isFinished();
                })) {
                return fail(Error::Kind::Network, u"timed out"_s);
            }
            return future.result();
        };
        Fake first;
        Fake second;
        FallbackLyricsProvider both(&first, &second);

        first.answer = synced;
        second.answer = plain;
        QCOMPARE(ask(both)->synced.size(), 1);
        QCOMPARE(second.asked, 0);

        first.answer = Lyrics{};
        QCOMPARE(ask(both)->plain, u"la la"_s);
        first.answer = offline;
        QCOMPARE(ask(both)->plain, u"la la"_s);

        // None anywhere: none, not an error, unless both failed.
        first.answer = Lyrics{};
        second.answer = offline;
        QVERIFY(ask(both).has_value());
        QVERIFY(ask(both)->isEmpty());
        first.answer = offline;
        QVERIFY(!ask(both).has_value());

        // Instrumental: no words to look further for.
        second.asked = 0;
        first.answer = instrumental;
        QVERIFY(ask(both)->instrumental);
        QCOMPARE(second.asked, 0);
    }
};

QTEST_GUILESS_MAIN(CoreTest)
#include "core_test.moc"
