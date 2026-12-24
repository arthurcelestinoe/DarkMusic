#include "FakeAudio.h"
#include "audiocache/CachedAudioResolver.h"
#include "playback/Player.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

namespace
{

//! Stands in for YouTube: serves one file, and can misbehave.
class Upstream : public QTcpServer
{
public:
    QByteArray content;
    int status = 206;
    qint64 cutAfter = -1; //!< drop the first connection after this many bytes
    qint64 holdAfter = -1; //!< send this much, the rest on release()
    QList<QByteArray> ranges;

    Upstream()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                answer(socket, socket->readAll());
            });
        });
        listen(QHostAddress::LocalHost);
    }

    QUrl url() const
    {
        return QUrl(u"http://127.0.0.1:%1/audio"_s.arg(serverPort()));
    }

    void release()
    {
        if (m_held) {
            m_held->write(m_rest);
            m_held->disconnectFromHost();
        }
    }

private:
    void answer(QTcpSocket *socket, const QByteArray &request)
    {
        const qsizetype at = request.toLower().indexOf("range: bytes=");
        const QByteArray range = request.mid(at + 13, request.indexOf("\r\n", at) - at - 13);
        ranges.append(range);
        if (status != 206) {
            socket->write("HTTP/1.1 " + QByteArray::number(status) + " No\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            socket->disconnectFromHost();
            return;
        }
        const qint64 from = range.first(range.indexOf('-')).toLongLong();
        const QByteArray body = content.sliced(from);
        socket->write("HTTP/1.1 206 Partial Content\r\nContent-Range: bytes " + QByteArray::number(from) + '-' + QByteArray::number(content.size() - 1)
                      + '/' + QByteArray::number(content.size()) + "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n");
        if (cutAfter >= 0) {
            socket->write(body.first(std::exchange(cutAfter, -1)));
            socket->disconnectFromHost();
        } else if (holdAfter >= 0) {
            socket->write(body.first(holdAfter));
            m_rest = body.sliced(holdAfter);
            m_held = socket;
        } else {
            socket->write(body);
            socket->disconnectFromHost();
        }
    }

    QPointer<QTcpSocket> m_held;
    QByteArray m_rest;
};

QByteArray noise(int size)
{
    QByteArray data(size, Qt::Uninitialized);
    for (int i = 0; i < size; ++i) {
        data[i] = char((i * 31 + i / 251) % 256);
    }
    return data;
}

void touch(const QString &path, const QByteArray &data = "x")
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

QByteArray contents(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

class AudioCacheTest : public QObject
{
    Q_OBJECT

    QNetworkAccessManager m_network;

    std::unique_ptr<QNetworkReply> get(const QUrl &url, const QByteArray &range = {})
    {
        QNetworkRequest request(url);
        if (!range.isEmpty()) {
            request.setRawHeader("Range", "bytes=" + range);
        }
        return std::unique_ptr<QNetworkReply>(m_network.get(request));
    }

    static int status(const std::unique_ptr<QNetworkReply> &reply)
    {
        return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    }

    static AudioProxy::Source source(const Upstream &upstream, const QTemporaryDir &dir)
    {
        return {u"a"_s, upstream.url(), u"audio/webm; codecs=\"opus\""_s, dir.filePath(u"a.part"_s), dir.filePath(u"a.audio"_s)};
    }

private Q_SLOTS:
    void keepsTheLastPlayed()
    {
        QTemporaryDir dir;
        AudioCache cache(dir.path(), 3);
        for (const QString &id : {u"a"_s, u"b"_s, u"c"_s}) {
            touch(cache.path(id));
            cache.noteAdded(id);
            cache.notePlayed(id);
            QTest::qSleep(5);
        }
        cache.notePlayed(u"a"_s); // so "b" is now the oldest
        QTest::qSleep(5);

        // Preloaded but never played: goes before any that was.
        touch(cache.path(u"skipped"_s));
        cache.noteAdded(u"skipped"_s);
        QVERIFY(cache.find(u"skipped"_s));
        cache.notePlayed(u"c"_s);
        QVERIFY(!cache.find(u"skipped"_s));
        QVERIFY(cache.find(u"b"_s));

        // Starts playing before the download is done.
        QTest::qSleep(5);
        cache.notePlayed(u"d"_s);
        touch(cache.path(u"d"_s));
        cache.noteAdded(u"d"_s);
        QVERIFY(cache.find(u"d"_s));
        QVERIFY(!cache.find(u"b"_s));

        // The limit can change, and the order survives a restart.
        AudioCache again(dir.path(), 3);
        again.setLimit(1);
        QVERIFY(again.find(u"d"_s));
        QVERIFY(!again.find(u"a"_s));
        again.setLimit(0);
        QVERIFY(!again.find(u"d"_s));
        QVERIFY(!again.accepts(u"d"_s));
    }

    // Skipped tracks never finish downloading; their marks must not pile up.
    void forgetsOldPlayedWhileDownloading()
    {
        QTemporaryDir dir;
        AudioCache cache(dir.path(), 2);
        touch(cache.path(u"kept"_s));
        cache.noteAdded(u"kept"_s);
        cache.notePlayed(u"kept"_s);
        QTest::qSleep(5);

        cache.notePlayed(u"old"_s);
        for (int i = 0; i < 100; ++i) {
            cache.notePlayed(u"skipped%1"_s.arg(i));
        }
        // Its mark is gone: it counts as only preloaded.
        touch(cache.path(u"old"_s));
        cache.noteAdded(u"old"_s);
        touch(cache.path(u"new"_s));
        cache.noteAdded(u"new"_s);
        cache.notePlayed(u"new"_s);
        QVERIFY(cache.find(u"kept"_s));
        QVERIFY(!cache.find(u"old"_s));

        // A recent mark still counts.
        cache.notePlayed(u"recent"_s);
        QTest::qSleep(5);
        touch(cache.path(u"recent"_s));
        cache.noteAdded(u"recent"_s);
        QVERIFY(cache.find(u"recent"_s));
        QVERIFY(!cache.find(u"kept"_s));
    }

    void cleansUpAndChecksIds()
    {
        QTemporaryDir dir;
        touch(dir.filePath(u"a.part"_s));
        AudioCache cache(dir.path());
        QCOMPARE(cache.limit(), 20);
        QVERIFY(!QFile::exists(dir.filePath(u"a.part"_s)));
        QVERIFY(cache.accepts(u"-J0CMgqu_5o"_s));
        QVERIFY(!cache.accepts(u"../a"_s));
        QVERIFY(!cache.accepts(QString()));
    }

    void servesAndSaves()
    {
        QTemporaryDir dir;
        Upstream upstream;
        upstream.content = noise(3'000'000);
        AudioProxy proxy;
        QSignalSpy downloaded(&proxy, &AudioProxy::downloaded);
        const QUrl url = proxy.publish(source(upstream, dir));
        QTest::qWait(50);
        QVERIFY(upstream.ranges.isEmpty()); // nothing before it is wanted

        const auto whole = get(url);
        const auto middle = get(url, "1000-1999");
        const auto tail = get(url, "2500000-");
        QTRY_VERIFY(whole->isFinished() && middle->isFinished() && tail->isFinished());
        QCOMPARE(status(whole), 200);
        QCOMPARE(whole->header(QNetworkRequest::ContentTypeHeader).toString(), u"audio/webm"_s);
        QVERIFY(whole->readAll() == upstream.content);
        QCOMPARE(status(middle), 206);
        QCOMPARE(middle->rawHeader("Content-Range"), "bytes 1000-1999/3000000");
        QVERIFY(middle->readAll() == upstream.content.sliced(1000, 1000));
        QVERIFY(tail->readAll() == upstream.content.sliced(2'500'000));
        QCOMPARE(upstream.ranges.size(), 1); // one download for all of them

        QTRY_COMPARE(downloaded.count(), 1);
        QVERIFY(contents(dir.filePath(u"a.audio"_s)) == upstream.content);
        QVERIFY(!QFile::exists(dir.filePath(u"a.part"_s)));

        // Seeking after it is complete, even once the cache has let it go.
        QFile::remove(dir.filePath(u"a.audio"_s));
        const auto later = get(url, "2999990-");
        QTRY_VERIFY(later->isFinished());
        QVERIFY(later->readAll() == upstream.content.sliced(2'999'990));
        const auto beyond = get(url, "3000000-");
        QTRY_VERIFY(beyond->isFinished());
        QCOMPARE(status(beyond), 416);
        QCOMPARE(upstream.ranges.size(), 1);

        // Only with the token.
        QUrl guess(url);
        guess.setPath(u"/x/a"_s);
        const auto other = get(guess);
        QTRY_VERIFY(other->isFinished());
        QCOMPARE(status(other), 404);
    }

    void servesWhileDownloading()
    {
        QTemporaryDir dir;
        Upstream upstream;
        upstream.content = noise(100'000);
        upstream.holdAfter = 40'000;
        AudioProxy proxy;
        const QUrl url = proxy.publish(source(upstream, dir));
        const auto reply = get(url);
        QTRY_COMPARE(reply->bytesAvailable(), 40'000);
        QVERIFY(!reply->isFinished());
        const auto ahead = get(url, "90000-"); // not there yet: waits
        QTest::qWait(50);
        QCOMPARE(ahead->bytesAvailable(), 0);
        upstream.release();
        QTRY_VERIFY(reply->isFinished() && ahead->isFinished());
        QVERIFY(reply->readAll() == upstream.content);
        QVERIFY(ahead->readAll() == upstream.content.sliced(90'000));
    }

    void resumesABrokenDownload()
    {
        QTemporaryDir dir;
        Upstream upstream;
        upstream.content = noise(500'000);
        upstream.cutAfter = 200'000;
        AudioProxy proxy;
        const auto reply = get(proxy.publish(source(upstream, dir)));
        QTRY_VERIFY(reply->isFinished());
        QVERIFY(reply->readAll() == upstream.content);
        QCOMPARE(upstream.ranges, (QList<QByteArray>{"0-", "200000-"}));
    }

    void reportsARejectedUrl()
    {
        QTemporaryDir dir;
        Upstream upstream;
        upstream.status = 403;
        AudioProxy proxy;
        const auto reply = get(proxy.publish(source(upstream, dir)));
        QTRY_VERIFY(reply->isFinished());
        QCOMPARE(status(reply), 502);
        QVERIFY(!QFile::exists(dir.filePath(u"a.part"_s)));
    }

    void stopsWhenAbandoned()
    {
        QTemporaryDir dir;
        Upstream upstream;
        upstream.content = noise(100'000);
        upstream.holdAfter = 40'000;
        AudioProxy proxy;
        {
            const auto reply = get(proxy.publish(source(upstream, dir)));
            QTRY_COMPARE(reply->bytesAvailable(), 40'000);
            reply->abort();
        }
        QVERIFY(QFile::exists(dir.filePath(u"a.part"_s)));
        QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(dir.filePath(u"a.part"_s)), 8000);
    }

    void playsThenPlaysFromDisk()
    {
        QTemporaryDir dir;
        writeSilence(dir.filePath(u"source.wav"_s), 60'000);
        Upstream upstream;
        upstream.content = contents(dir.filePath(u"source.wav"_s));
        FakeResolver inner;
        inner.urls[u"a"_s] = upstream.url();
        AudioCache cache(dir.filePath(u"cache"_s));
        AudioProxy proxy;
        CachedAudioResolver resolver(&inner, &cache, &proxy);
        Player player(&resolver);
        connect(&player, &Player::trackStarted, &cache, [&cache](const Track &track) {
            cache.notePlayed(track.videoId);
        });
        Track track;
        track.videoId = u"a"_s;

        player.play(track);
        QTRY_VERIFY(player.state() == Player::State::Playing && player.position() > 0);
        player.seek(30'000);
        QTRY_VERIFY(player.position() > 30'000);
        QTRY_VERIFY(cache.find(u"a"_s));
        player.stop();

        upstream.close(); // offline
        player.play(track);
        QTRY_VERIFY(player.state() == Player::State::Playing && player.position() > 0);
        QCOMPARE(inner.resolved.size(), 1);

        // A damaged file is dropped and fetched again.
        player.stop();
        touch(cache.path(u"a"_s), "not audio");
        QVERIFY(upstream.listen(QHostAddress::LocalHost));
        inner.urls[u"a"_s] = upstream.url();
        player.play(track);
        QTRY_VERIFY(player.state() == Player::State::Playing && player.position() > 0);
        QCOMPARE(inner.invalidated, QStringList{u"a"_s});
        QTRY_VERIFY(contents(cache.path(u"a"_s)) == upstream.content);

        // Off: the original URL.
        cache.setLimit(0);
        const auto direct = resolver.resolve(u"a"_s).result();
        QCOMPARE(direct->audio.first().url, upstream.url());
    }
};

QTEST_GUILESS_MAIN(AudioCacheTest)

#include "audiocache_test.moc"
