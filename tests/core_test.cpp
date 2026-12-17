// Backend-independent logic.

#include "core/PlayQueue.h"

#include <QRandomGenerator>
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
};

QTEST_GUILESS_MAIN(CoreTest)
#include "core_test.moc"
