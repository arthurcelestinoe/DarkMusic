// Offline tests: parsers and selection logic, no network.

#include "core/StreamManifest.h"
#include "providers/innertube/ClientProfile.h"
#include "providers/innertube/PlayerResponse.h"
#include "providers/innertube/SearchParser.h"
#include "providers/innertube/VisitorData.h"

#include <QFile>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace DarkMusic;
using namespace DarkMusic::InnerTube;

static QByteArray fixture(const char *name)
{
    QFile file(QFINDTESTDATA(u"data/"_s + QLatin1StringView(name)));
    if (!file.open(QIODevice::ReadOnly)) {
        qFatal("missing fixture %s", name);
    }
    return file.readAll();
}

class InnerTubeTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void bundledProfilesLoad()
    {
        const auto profiles = loadClientProfiles();
        QVERIFY2(profiles.has_value(), profiles ? "" : qPrintable(profiles.error().message));
        QCOMPARE(profiles->first().id, u"visionos"_s);
        QCOMPARE(profiles->first().clientName(), u"VISIONOS"_s);
    }

    void playerResponse()
    {
        const QByteArray json = fixture("player_ok.json");
        const auto manifest = parsePlayerResponse(json, u"ios"_s);
        QVERIFY(manifest.has_value());
        QCOMPARE(manifest->videoId, u"abc"_s);
        QCOMPARE(manifest->audio.size(), 2); // video and ciphered streams dropped
        for (const AudioStream &stream : manifest->audio) {
            QVERIFY(stream.url.query().endsWith(u"range=0-"_s)); // or YouTube throttles it
        }
        QCOMPARE(manifest->audio.first().itag, 140); // sorted by bitrate
        QCOMPARE(manifest->expiresAt.toSecsSinceEpoch(), 1800000000);
        QCOMPARE(manifest->audio.last().codec, AudioStream::Codec::Opus);
        QCOMPARE(manifest->audio.last().loudnessDb, -3.5);
    }

    void playerResponseUnplayable()
    {
        const auto r = parsePlayerResponse(fixture("player_login_required.json"), u"x"_s);
        QVERIFY(!r);
        QCOMPARE(r.error().kind, Error::Kind::Unplayable);
        QCOMPARE(r.error().message, u"LOGIN_REQUIRED: Sign in"_s);
    }

    void playerResponseOnlyCiphered()
    {
        const auto r = parsePlayerResponse(fixture("player_ciphered.json"), u"x"_s);
        QVERIFY(!r);
        QCOMPARE(r.error().kind, Error::Kind::NoStreams);
    }

    void pickPrefersOpusThenAac()
    {
        StreamManifest m;
        for (int itag : {139, 140, 249, 251}) {
            AudioStream s;
            s.itag = itag;
            m.audio.append(s);
        }
        QCOMPARE(m.pick(StreamManifest::Quality::High)->itag, 251);
        QCOMPARE(m.pick(StreamManifest::Quality::Low)->itag, 249);
        QCOMPARE(m.pick(StreamManifest::Quality::High, true)->itag, 140);
        QVERIFY(!StreamManifest{}.pick(StreamManifest::Quality::High));
    }

    void visitorData()
    {
        const auto value = parseSwJsData(fixture("sw_js_data.txt"));
        QVERIFY(value.has_value());
        QCOMPARE(*value, u"CgtTESTVISITOR%3D%3D"_s);
        QVERIFY(!parseSwJsData(")]}'[]"));
    }

    void durations()
    {
        QCOMPARE(parseDuration(u"3:45"), 225);
        QCOMPARE(parseDuration(u"1:02:03"), 3723);
        QCOMPARE(parseDuration(u"Song"), -1);
        QCOMPARE(parseDuration(u"2024"), -1);
    }

    void coverUrls()
    {
        QCOMPARE(coverUrl(u"https://yt3.googleusercontent.com/abc=w120-h120-l90-rj"_s),
                 QUrl(u"https://yt3.googleusercontent.com/abc=w360-h360-l90-rj"_s));
        // Other hosts use fixed file names: left alone.
        QCOMPARE(coverUrl(u"https://yt3.googleusercontent.com/abc=w360-h360-l90-rj"_s, 720),
                 QUrl(u"https://yt3.googleusercontent.com/abc=w720-h720-l90-rj"_s));
        QCOMPARE(coverUrl(u"https://i.ytimg.com/vi/abc/hqdefault.jpg"_s), QUrl(u"https://i.ytimg.com/vi/abc/hqdefault.jpg"_s));
    }

    void songSearch()
    {
        const QByteArray json = fixture("search_songs.json");
        const auto tracks = parseSongSearch(json);
        QVERIFY(tracks.has_value());
        QCOMPARE(tracks->size(), 1);
        const Track &t = tracks->first();
        QCOMPARE(t.videoId, u"vid1"_s);
        QCOMPARE(t.title, u"Get Lucky"_s);
        QCOMPARE(t.artists, QStringList{u"Daft Punk"_s});
        QCOMPARE(t.album, u"Random Access Memories"_s);
        QCOMPARE(t.durationSeconds, 369);
        QCOMPARE(t.thumbnail, QUrl(u"https://t/l"_s));
    }
};

QTEST_GUILESS_MAIN(InnerTubeTest)
#include "innertube_test.moc"
