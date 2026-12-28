// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// Backend-independent logic.

#include "core/Lyrics.h"
#include "core/PlayQueue.h"

#include <QElapsedTimer>
#include <QRandomGenerator>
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
}

class CoreTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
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
