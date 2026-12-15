// Storage and caching tests: in-memory SQLite, fake resolver, no network.

#include "core/CachingStreamResolver.h"
#include "storage/Database.h"
#include "storage/SqliteKeyValueStore.h"
#include "storage/SqliteLibrary.h"
#include "storage/SqliteStreamCache.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QSignalSpy>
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
        QCOMPARE(m_db->schemaVersion(), 1);
    }

    void fileDatabasePersists()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"t.sqlite"_s);
        {
            auto db = Database::open(path);
            QVERIFY(db.has_value());
            QCOMPARE((*db)->schemaVersion(), 1);
            SqliteKeyValueStore(db->get()).setValue(u"k"_s, u"v"_s);
        }
        auto db = Database::open(path);
        QVERIFY(db.has_value());
        QCOMPARE((*db)->schemaVersion(), 1);
        QCOMPARE(SqliteKeyValueStore(db->get()).value(u"k"_s), u"v"_s);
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
};

QTEST_GUILESS_MAIN(StorageTest)
#include "storage_test.moc"
