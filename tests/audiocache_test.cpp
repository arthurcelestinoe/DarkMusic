// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "FakeAudio.h"
#include "audiocache/CachedAudioResolver.h"
#include "audiocache/OfflineAudio.h"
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

    void waitsForTheLastToLeave()
    {
        QTemporaryDir dir;
        Upstream upstream;
        upstream.content = noise(100'000);
        upstream.holdAfter = 40'000;
        AudioProxy proxy;
        const QUrl url = proxy.publish(source(upstream, dir));
        {
            const auto reply = get(url);
            QTRY_COMPARE(reply->bytesAvailable(), 40'000);
            reply->abort();
        }
        QTest::qWait(3'000);
        {
            const auto reply = get(url, "1000-");
            QTRY_COMPARE(reply->bytesAvailable(), 39'000);
            QTest::qWait(1'000);
            reply->abort();
        }
        // The first one's time is up, not the second's.
        QTest::qWait(2'000);
        QVERIFY(QFile::exists(dir.filePath(u"a.part"_s)));
        QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(dir.filePath(u"a.part"_s)), 6000);
    }

    void boundsIdleConnections()
    {
        AudioProxy proxy;
        QTemporaryDir dir;
        Upstream upstream;
        upstream.content = noise(1'000);
        const QUrl url = proxy.publish(source(upstream, dir));
        std::vector<std::unique_ptr<QTcpSocket>> sockets;
        for (int i = 0; i < 40; ++i) {
            sockets.push_back(std::make_unique<QTcpSocket>());
            sockets.back()->connectToHost(QHostAddress::LocalHost, url.port());
        }
        const auto open = [&] {
            return std::ranges::count_if(sockets, [](const auto &socket) {
                return socket->state() == QAbstractSocket::ConnectedState;
            });
        };
        QTRY_COMPARE(open(), 32);
        // And none waits forever for a request.
        QTRY_COMPARE_WITH_TIMEOUT(open(), 0, 12'000);
        sockets.clear();
        const auto reply = get(url, "0-0"); // room again
        QTRY_VERIFY(reply->isFinished());
        QCOMPARE(reply->error(), QNetworkReply::NoError);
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

    void downloadsTheQualityChosen()
    {
        QTemporaryDir dir;
        Upstream high;
        high.content = noise(200'000);
        Upstream low;
        low.content = noise(50'000);
        FakeResolver inner;
        inner.urls = {{u"a"_s, high.url()}, {u"b"_s, high.url()}};
        inner.lowUrls = {{u"a"_s, low.url()}, {u"b"_s, low.url()}};

        OfflineAudio offline(dir.filePath(u"offline"_s), &inner);
        offline.setWanted({u"a"_s});
        QTRY_VERIFY(offline.find(u"a"_s));
        QVERIFY(contents(*offline.find(u"a"_s)) == high.content);
        offline.setQuality(StreamManifest::Quality::Low);
        offline.setWanted({u"a"_s, u"b"_s});
        QTRY_VERIFY(offline.find(u"b"_s));
        QVERIFY(contents(*offline.find(u"b"_s)) == low.content);
        QVERIFY(contents(*offline.find(u"a"_s)) == high.content); // kept as it was

        // The cache is filled with the quality chosen, through the proxy.
        AudioCache cache(dir.filePath(u"cache"_s));
        AudioProxy proxy;
        CachedAudioResolver resolver(&inner, &cache, &proxy);
        resolver.setQuality(StreamManifest::Quality::Low);
        const auto manifest = resolver.resolve(u"a"_s).result();
        QCOMPARE(manifest->audio.size(), 1);
        QCOMPARE(manifest->audio.first().itag, 249);
        QNetworkAccessManager network;
        QNetworkReply *reply = network.get(QNetworkRequest(manifest->audio.first().url));
        QTRY_VERIFY(reply->isFinished());
        QVERIFY(reply->readAll() == low.content);
        cache.notePlayed(u"a"_s);
        QTRY_VERIFY(cache.find(u"a"_s));
        QVERIFY(contents(*cache.find(u"a"_s)) == low.content);
        delete reply;
    }

    void keepsTracksOffline()
    {
        QTemporaryDir dir;
        Upstream upstream;
        upstream.content = noise(300'000);
        FakeResolver resolver;
        resolver.urls[u"a"_s] = upstream.url();
        resolver.urls[u"b"_s] = upstream.url();
        OfflineAudio offline(dir.filePath(u"offline"_s), &resolver);
        QSignalSpy changed(&offline, &OfflineAudio::changed);

        offline.setWanted({u"a"_s, u"b"_s, u"../x"_s, u"a"_s});
        QCOMPARE(offline.wanted(), (QStringList{u"a"_s, u"b"_s}));
        QCOMPARE(offline.pendingCount(), 2);
        QTRY_VERIFY(offline.find(u"a"_s) && offline.find(u"b"_s));
        QCOMPARE(changed.count(), 2);
        QCOMPARE(offline.pendingCount(), 0);
        QVERIFY(contents(*offline.find(u"b"_s)) == upstream.content);
        // One at a time, in the order wanted.
        QCOMPARE(resolver.resolved, (QStringList{u"a"_s, u"b"_s}));
        QVERIFY(QDir(dir.filePath(u"offline"_s)).entryList({u"*.part"_s}, QDir::Files).isEmpty());

        // No longer wanted: deleted. Wanted still: no download again.
        offline.setWanted({u"b"_s});
        QVERIFY(!offline.find(u"a"_s));
        QCOMPARE(changed.count(), 3);
        QCOMPARE(resolver.resolved.size(), 2);

        // Still there after a restart; a broken file is fetched again.
        OfflineAudio again(dir.filePath(u"offline"_s), &resolver);
        QVERIFY(again.find(u"b"_s));
        again.setWanted({u"b"_s});
        again.redownload(u"b"_s);
        QTRY_VERIFY(again.find(u"b"_s));
        QCOMPARE(resolver.resolved.size(), 3);
    }

    void replacesAnUndecodableFileOnlyWithAWholeOne()
    {
        QTemporaryDir dir;
        Upstream upstream;
        upstream.content = noise(300'000);
        FakeResolver resolver;
        resolver.urls[u"a"_s] = upstream.url();
        const QString file = dir.filePath(u"offline/a.audio"_s);
        QDir().mkpath(dir.filePath(u"offline"_s));
        touch(file, "not audio");
        OfflineAudio offline(dir.filePath(u"offline"_s), &resolver);
        offline.setWanted({u"a"_s});
        QVERIFY(offline.find(u"a"_s));

        // No network: not offered meanwhile, but not lost either.
        resolver.failures[u"a"_s] = 1;
        offline.redownload(u"a"_s);
        QVERIFY(!offline.find(u"a"_s));
        QTRY_COMPARE(resolver.invalidated.size(), 1);
        QCOMPARE(contents(file), "not audio");
        // The fault may not have been the file's: offered again next run.
        QVERIFY(OfflineAudio(dir.filePath(u"offline"_s), &resolver).find(u"a"_s));

        offline.resetNetwork(); // tries again
        QTRY_VERIFY(offline.find(u"a"_s));
        QVERIFY(contents(file) == upstream.content);
    }

    void aFailedWriteIsNoDownload()
    {
        QTemporaryDir dir;
        Upstream upstream;
        upstream.content = noise(300'000);
        FakeResolver resolver;
        resolver.urls[u"a"_s] = upstream.url();
        OfflineAudio offline(dir.filePath(u"offline"_s), &resolver);
        offline.setRetryDelay(100);
        // The disk full: QFile takes the bytes into its buffer all the same.
        QVERIFY(QFile::link(u"/dev/full"_s, dir.filePath(u"offline/a.part"_s)));
        offline.setWanted({u"a"_s});
        QTRY_VERIFY(resolver.invalidated.contains(u"a"_s));
        QVERIFY(!QFile::exists(dir.filePath(u"offline/a.audio"_s)));
        // Room again: complete, and whole.
        QTRY_VERIFY(offline.find(u"a"_s));
        QVERIFY(contents(*offline.find(u"a"_s)) == upstream.content);
    }

    void waitsForRoom()
    {
        QTemporaryDir dir;
        Upstream upstream;
        upstream.content = noise(300'000);
        FakeResolver resolver;
        resolver.urls[u"a"_s] = upstream.url();
        OfflineAudio offline(dir.filePath(u"offline"_s), &resolver);
        QSignalSpy changed(&offline, &OfflineAudio::changed);
        qint64 free = 100LL * 1024 * 1024; // below what is left for the rest
        offline.setFreeSpace([&free] {
            return free;
        });
        offline.setWanted({u"a"_s});
        QVERIFY(offline.isOutOfSpace());
        QCOMPARE(changed.count(), 1);
        QVERIFY(resolver.resolved.isEmpty()); // not tried track after track

        // Room, but not for this track (its size comes with the answer).
        free = 200LL * 1024 * 1024 + 100'000;
        offline.setWanted({u"a"_s});
        QTRY_VERIFY(offline.isOutOfSpace());
        QCOMPARE(resolver.resolved.size(), 1);
        QVERIFY(QDir(dir.filePath(u"offline"_s)).entryList({u"*.part"_s}, QDir::Files).isEmpty());

        free = 1LL << 40;
        offline.setWanted({u"a"_s});
        QTRY_VERIFY(offline.find(u"a"_s));
        QVERIFY(!offline.isOutOfSpace());
    }

    void waitsForWifiWhenHeld()
    {
        QTemporaryDir dir;
        Upstream upstream;
        upstream.content = noise(300'000);
        upstream.holdAfter = 100'000;
        AudioCache cache(dir.filePath(u"cache"_s));
        touch(cache.path(u"c"_s), "played");
        FakeResolver resolver;
        resolver.urls[u"a"_s] = upstream.url();
        OfflineAudio offline(dir.filePath(u"offline"_s), &resolver, &cache);
        offline.setWanted({u"a"_s, u"c"_s});
        QTRY_COMPARE(resolver.resolved, QStringList{u"a"_s});
        QTRY_VERIFY(QFile::exists(dir.filePath(u"offline/a.part"_s)));

        // On mobile data: the download stops; what was played is copied all the same.
        QSignalSpy changed(&offline, &OfflineAudio::changed);
        offline.setHeld(true);
        QVERIFY(offline.isHeld());
        QVERIFY(changed.count() >= 1);
        QVERIFY(!QFile::exists(dir.filePath(u"offline/a.part"_s)));
        QVERIFY(offline.find(u"c"_s));
        offline.resetNetwork(); // a network change does not start it either
        QTest::qWait(100);
        QCOMPARE(resolver.resolved, QStringList{u"a"_s});
        QVERIFY(!offline.find(u"a"_s));

        // On Wi-Fi again.
        upstream.holdAfter = -1;
        offline.setHeld(false);
        QTRY_VERIFY(offline.find(u"a"_s));
        QVERIFY(contents(*offline.find(u"a"_s)) == upstream.content);
    }

    void copiesWhatWasPlayedLately()
    {
        QTemporaryDir dir;
        AudioCache cache(dir.filePath(u"cache"_s));
        touch(cache.path(u"c"_s), "played");
        FakeResolver resolver;
        OfflineAudio offline(dir.filePath(u"offline"_s), &resolver, &cache);
        offline.setWanted({u"c"_s});
        QVERIFY(offline.find(u"c"_s));
        QCOMPARE(contents(*offline.find(u"c"_s)), "played");
        QVERIFY(resolver.resolved.isEmpty());
    }

    void triesAgainLater()
    {
        QTemporaryDir dir;
        Upstream upstream;
        upstream.content = noise(500'000);
        upstream.cutAfter = 200'000;
        FakeResolver resolver;
        resolver.urls[u"a"_s] = upstream.url();
        resolver.urls[u"b"_s] = upstream.url();
        resolver.failures[u"a"_s] = 1; // no network, say
        OfflineAudio offline(dir.filePath(u"offline"_s), &resolver);
        offline.setRetryDelay(100);
        offline.setWanted({u"a"_s, u"b"_s});
        // b meanwhile, carrying on where its download broke off.
        QTRY_VERIFY(offline.find(u"b"_s));
        QVERIFY(contents(*offline.find(u"b"_s)) == upstream.content);
        // (a may have been tried again since: its requests come after.)
        QCOMPARE(upstream.ranges.first(2), (QList<QByteArray>{"0-", "200000-"}));
        QCOMPARE(resolver.invalidated, QStringList{u"a"_s});
        QTRY_VERIFY(offline.find(u"a"_s));

        // A refused URL is resolved afresh next time.
        upstream.status = 403;
        resolver.urls[u"d"_s] = upstream.url();
        offline.setWanted({u"a"_s, u"b"_s, u"d"_s});
        QTRY_COMPARE(resolver.invalidated.size(), 2);
        QVERIFY(!offline.find(u"d"_s));
        upstream.status = 206;
        QTRY_VERIFY(offline.find(u"d"_s));
    }

    void playsOfflineTracksFirst()
    {
        QTemporaryDir dir;
        FakeResolver inner;
        AudioCache cache(dir.filePath(u"cache"_s));
        AudioProxy proxy;
        OfflineAudio offline(dir.filePath(u"offline"_s), &inner, &cache);
        touch(cache.path(u"a"_s));
        offline.setWanted({u"a"_s});
        CachedAudioResolver resolver(&inner, &cache, &proxy, &offline);
        const auto played = resolver.resolve(u"a"_s).result();
        QCOMPARE(played->source, u"offline"_s);
        QCOMPARE(played->audio.first().url, QUrl::fromLocalFile(*offline.find(u"a"_s)));

        // A URL failing says nothing about the file, which may be all there is.
        resolver.invalidate(u"a"_s);
        QVERIFY(offline.find(u"a"_s));
        QVERIFY(cache.find(u"a"_s));

        // Would not decode: downloaded again, and not copied from the cache.
        resolver.invalidateAudio(u"a"_s);
        QVERIFY(!offline.find(u"a"_s));
        QVERIFY(!cache.find(u"a"_s));
    }
};

QTEST_GUILESS_MAIN(AudioCacheTest)

#include "audiocache_test.moc"
