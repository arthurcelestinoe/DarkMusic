// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// Offline tests: parsers and selection logic, and the resolver against a local
// server standing in for YouTube.

#include "core/StreamManifest.h"
#include "providers/innertube/Http.h"
#include "providers/innertube/CatalogParser.h"
#include "providers/innertube/ClientProfile.h"
#include "providers/innertube/JsonPath.h"
#include "providers/innertube/YTMusicProvider.h"
#include "providers/innertube/InnerTubeStreamResolver.h"
#include "providers/innertube/PlayerResponse.h"
#include "providers/innertube/SearchParser.h"
#include "providers/innertube/VisitorData.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QTcpSocket>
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

namespace
{

const QString FixtureVisitor = u"CgtTESTVISITOR%3D%3D"_s; // in sw_js_data.txt

//! Stands in for YouTube: /player, /sw.js_data and one audio stream.
class FakeYouTube : public QTcpServer
{
public:
    QString acceptedVisitor = FixtureVisitor; //!< empty: refuses every one
    qint64 audioSize = 1000;
    bool sendLength = true;
    int playerRequests = 0;
    int visitorFetches = 0;
    int browseRequests = 0;
    bool failContinuation = false;
    QString answeredVideo = u"abc"_s; //!< the player's videoDetails.videoId
    bool headerlessPlaylist = false; //!< a first page in a format we do not know
    bool endlessPlaylist = false; //!< every page has a next one
    bool failFeaturedSearch = false;
    int homeRequests = 0;
    bool failCharts = false;
    int homeContinuations = 2; //!< pages after the first, the last without a next
    bool failHomeContinuation = false;
    //! Featured playlists sent this many times over, under distinct ids.
    int featuredCopies = 1;

    FakeYouTube()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            auto buffer = std::make_shared<QByteArray>();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer] {
                buffer->append(socket->readAll());
                const qsizetype end = buffer->indexOf("\r\n\r\n");
                if (end < 0) {
                    return;
                }
                const QByteArray head = buffer->first(end).toLower();
                const qsizetype at = head.indexOf("content-length: ");
                const qsizetype length = at < 0 ? 0 : head.mid(at + 16, head.indexOf("\r\n", at) - at - 16).toLongLong();
                if (buffer->size() < end + 4 + length) {
                    return;
                }
                answer(socket, buffer->first(end), buffer->mid(end + 4, length));
            });
        });
        listen(QHostAddress::LocalHost);
    }

    QUrl url(const QString &path) const
    {
        return QUrl(u"http://127.0.0.1:%1%2"_s.arg(serverPort()).arg(path));
    }

private:
    static void reply(QTcpSocket *socket, const QByteArray &status, const QByteArray &body, const QByteArray &headers = {})
    {
        socket->write("HTTP/1.1 " + status + "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n" + headers
                      + "\r\n" + body);
        socket->disconnectFromHost();
    }

    void answer(QTcpSocket *socket, const QByteArray &head, const QByteArray &body)
    {
        const QByteArray target = head.split(' ').value(1);
        if (target.startsWith("/youtubei/v1/search")) {
            // Featured playlists: "...QQoADgB...", community: "...QQoAEAB...".
            const bool featured = QJsonDocument::fromJson(body)[u"params"_s].toString().contains(u"QQoADgB"_s);
            if (featured && failFeaturedSearch) {
                reply(socket, "500 Internal Server Error", {});
            } else {
                QByteArray json = fixture(featured ? "search_playlists_featured.json" : "search_playlists_community.json");
                if (featured && featuredCopies > 1) {
                    // Each copy's rows under new ids: "VLRDCLAK" -> "VLRDCLAK1"...
                    QJsonObject doc = QJsonDocument::fromJson(json).object();
                    QJsonArray rows;
                    const QList<QJsonObject> original = findAll(doc[u"contents"_s], u"musicResponsiveListItemRenderer");
                    for (int copy = 0; copy < featuredCopies; ++copy) {
                        for (QJsonObject row : original) {
                            QJsonObject endpoint = row[u"navigationEndpoint"_s].toObject();
                            QJsonObject browse = endpoint[u"browseEndpoint"_s].toObject();
                            browse[u"browseId"_s] = QString(browse[u"browseId"_s].toString() + QString::number(copy));
                            endpoint[u"browseEndpoint"_s] = browse;
                            row[u"navigationEndpoint"_s] = endpoint;
                            rows.append(QJsonObject{{u"musicResponsiveListItemRenderer"_s, row}});
                        }
                    }
                    json = QJsonDocument(QJsonObject{{u"contents"_s, rows}}).toJson();
                }
                reply(socket, "200 OK", json);
            }
        } else if (target.startsWith("/youtubei/v1/browse") && body.contains("FEmusic_charts")) {
            reply(socket, failCharts ? "500 Internal Server Error" : "200 OK", failCharts ? QByteArray() : fixture("browse_charts.json"));
        } else if (target.startsWith("/youtubei/v1/browse") && (target.contains("ctoken=") || body.contains("FEmusic_home"))) {
            ++homeRequests;
            if (!target.contains("ctoken=")) {
                reply(socket, "200 OK", fixture("browse_home.json"));
                return;
            }
            // Later pages belong to the first one's session; without it they
            // come back empty, as on the service.
            const QString visitor = QJsonDocument::fromJson(fixture("browse_home.json"))[u"responseContext"_s][u"visitorData"_s].toString();
            if (failHomeContinuation) {
                reply(socket, "500 Internal Server Error", {});
            } else if (!head.contains(QByteArray("X-Goog-Visitor-Id: " + visitor.toLatin1()))) {
                reply(socket, "200 OK", "{}");
            } else {
                QJsonObject page = QJsonDocument::fromJson(fixture("browse_home_continuation.json")).object();
                if (homeRequests > homeContinuations) {
                    QJsonObject contents = page[u"continuationContents"_s].toObject();
                    QJsonObject sections = contents[u"sectionListContinuation"_s].toObject();
                    sections.remove(u"continuations"_s);
                    contents[u"sectionListContinuation"_s] = sections;
                    page[u"continuationContents"_s] = contents;
                }
                reply(socket, "200 OK", QJsonDocument(page).toJson());
            }
        } else if (target.startsWith("/youtubei/v1/browse")) {
            ++browseRequests;
            if (!QJsonDocument::fromJson(body)[u"continuation"_s].isString()) {
                reply(socket, "200 OK", headerlessPlaylist ? QByteArray("{}") : fixture("browse_playlist.json"));
            } else if (endlessPlaylist) {
                reply(socket, "200 OK", fixture("browse_playlist.json"));
            } else if (failContinuation) {
                reply(socket, "500 Internal Server Error", {});
            } else {
                reply(socket, "200 OK", fixture("browse_playlist_continuation.json"));
            }
        } else if (target.startsWith("/huge")) {
            reply(socket, "200 OK", QByteArray(MaxResponseBytes + 1, ' '));
        } else if (target.startsWith("/sw.js_data")) {
            ++visitorFetches;
            reply(socket, "200 OK", fixture("sw_js_data.txt"));
        } else if (target.startsWith("/player")) {
            ++playerRequests;
            const QString visitor = QJsonDocument::fromJson(body)[u"context"_s][u"client"_s][u"visitorData"_s].toString();
            reply(socket, "200 OK", QJsonDocument(visitor == acceptedVisitor && !visitor.isEmpty() ? playable() : refused()).toJson());
        } else if (target.startsWith("/audio")) {
            const QByteArray lower = head.toLower();
            const qsizetype at = lower.indexOf("range: bytes=") + 13;
            const QList<QByteArray> range = lower.mid(at, lower.indexOf('\n', at) - at).trimmed().split('-');
            const qint64 first = range.value(0).toLongLong();
            if (first >= audioSize) {
                reply(socket, "416 Range Not Satisfiable", {}, "Content-Range: bytes */" + QByteArray::number(audioSize) + "\r\n");
                return;
            }
            const qint64 last = std::min(range.value(1).toLongLong(), audioSize - 1);
            reply(socket, "206 Partial Content", QByteArray(last - first + 1, 'a'),
                  "Content-Range: bytes " + QByteArray::number(first) + '-' + QByteArray::number(last) + '/' + QByteArray::number(audioSize) + "\r\n");
        } else {
            reply(socket, "404 Not Found", {});
        }
    }

    QJsonObject playable() const
    {
        QJsonObject format{
            {u"itag"_s, 251},
            {u"mimeType"_s, u"audio/webm; codecs=\"opus\""_s},
            {u"bitrate"_s, 1000},
            {u"url"_s, url(u"/audio"_s).toString()},
        };
        if (sendLength) {
            format.insert(u"contentLength"_s, QString::number(audioSize));
        }
        return QJsonObject{
            {u"playabilityStatus"_s, QJsonObject{{u"status"_s, u"OK"_s}}},
            {u"videoDetails"_s, QJsonObject{{u"videoId"_s, answeredVideo}}},
            {u"streamingData"_s, QJsonObject{{u"adaptiveFormats"_s, QJsonArray{format}}}},
        };
    }

    static QJsonObject refused()
    {
        return QJsonObject{{u"playabilityStatus"_s,
                            QJsonObject{{u"status"_s, u"LOGIN_REQUIRED"_s}, {u"reason"_s, u"Sign in to confirm you're not a bot"_s}}}};
    }
};

//! Sends what is meant for www.youtube.com to the fake.
class RedirectingNetwork : public QNetworkAccessManager
{
public:
    explicit RedirectingNetwork(const FakeYouTube *fake)
        : m_fake(fake)
    {
    }

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &original, QIODevice *data) override
    {
        QNetworkRequest request(original);
        if (request.url().host() == u"www.youtube.com"_s || request.url().host() == u"music.youtube.com"_s) {
            QUrl url = m_fake->url(request.url().path());
            url.setQuery(request.url().query());
            request.setUrl(url);
        }
        return QNetworkAccessManager::createRequest(op, request, data);
    }

private:
    const FakeYouTube *m_fake;
};

class MemoryStore : public KeyValueStore
{
public:
    QHash<QString, QString> values;

    std::optional<QString> value(const QString &key) const override
    {
        return values.contains(key) ? std::optional(values.value(key)) : std::nullopt;
    }
    void setValue(const QString &key, const QString &value, const QDateTime &) override
    {
        values.insert(key, value);
    }
    void remove(const QString &key) override
    {
        values.remove(key);
    }
};

} // namespace

class InnerTubeTest : public QObject
{
    Q_OBJECT

    static QList<ClientProfile> profiles(const FakeYouTube &fake)
    {
        QList<ClientProfile> result;
        for (const QString &id : {u"one"_s, u"two"_s}) {
            ClientProfile profile;
            profile.id = id;
            profile.url = fake.url(u"/player"_s);
            profile.client = QJsonObject{{u"clientName"_s, id}, {u"clientVersion"_s, u"1"_s}};
            result.append(profile);
        }
        return result;
    }

    static Result<StreamManifest> resolve(InnerTubeStreamResolver &resolver)
    {
        auto future = resolver.resolve(u"abc"_s);
        if (!QTest::qWaitFor([&] { return future.isFinished(); }, 10'000)) {
            return fail(Error::Kind::Network, u"timed out"_s);
        }
        return future.result();
    }

private Q_SLOTS:
    void keepsAcceptedVisitorData()
    {
        FakeYouTube fake;
        RedirectingNetwork network(&fake);
        MemoryStore store;
        store.values.insert(u"innertube.visitorData"_s, FixtureVisitor);
        InnerTubeStreamResolver resolver(&network, profiles(fake), &store);

        const auto result = resolve(resolver);
        QVERIFY2(result, result ? "" : qPrintable(result.error().message));
        QCOMPARE(fake.playerRequests, 1);
        QCOMPARE(fake.visitorFetches, 0);
    }

    void offlineIsNotTheTracksFault()
    {
        // Every client failing for want of a network: the player waits for it,
        // instead of going on to the next track (which would fail as well).
        QTcpServer closed;
        QVERIFY(closed.listen(QHostAddress::LocalHost));
        const QUrl nowhere(u"http://127.0.0.1:%1/player"_s.arg(closed.serverPort()));
        closed.close();
        FakeYouTube fake;
        QList<ClientProfile> offline = profiles(fake);
        for (ClientProfile &profile : offline) {
            profile.url = nowhere;
        }
        QNetworkAccessManager network;
        MemoryStore store;
        store.values.insert(u"innertube.visitorData"_s, FixtureVisitor);
        InnerTubeStreamResolver resolver(&network, offline, &store);
        const auto result = resolve(resolver);
        QVERIFY(!result);
        QCOMPARE(result.error().kind, Error::Kind::Network);

        // Answered and refused: that is the track's.
        fake.acceptedVisitor = u"other"_s;
        RedirectingNetwork redirecting(&fake);
        InnerTubeStreamResolver answered(&redirecting, profiles(fake), &store);
        const auto refused = resolve(answered);
        QVERIFY(!refused);
        QVERIFY(refused.error().kind != Error::Kind::Network);
    }

    void refusesAnAnswerForAnotherVideo()
    {
        FakeYouTube fake;
        fake.answeredVideo = u"other"_s;
        RedirectingNetwork network(&fake);
        MemoryStore store;
        store.values.insert(u"innertube.visitorData"_s, FixtureVisitor);
        InnerTubeStreamResolver resolver(&network, profiles(fake), &store);

        const auto result = resolve(resolver);
        QVERIFY(!result);
        QVERIFY2(result.error().message.contains(u"other"_s), qPrintable(result.error().message));
        QCOMPARE(fake.playerRequests, 2); // the next client was tried
    }

    void renewsRefusedVisitorData()
    {
        FakeYouTube fake;
        RedirectingNetwork network(&fake);
        MemoryStore store;
        store.values.insert(u"innertube.visitorData"_s, u"STALE"_s);
        InnerTubeStreamResolver resolver(&network, profiles(fake), &store);

        const auto result = resolve(resolver);
        QVERIFY2(result, result ? "" : qPrintable(result.error().message));
        QCOMPARE(fake.playerRequests, 3); // both clients refused, then the first with the new one
        QCOMPARE(fake.visitorFetches, 1);
        QCOMPARE(store.values.value(u"innertube.visitorData"_s), FixtureVisitor);
    }

    void renewsVisitorDataOnlyOnce()
    {
        FakeYouTube fake;
        fake.acceptedVisitor.clear();
        RedirectingNetwork network(&fake);
        MemoryStore store;
        store.values.insert(u"innertube.visitorData"_s, u"STALE"_s);
        InnerTubeStreamResolver resolver(&network, profiles(fake), &store);

        const auto result = resolve(resolver);
        QVERIFY(!result);
        QCOMPARE(fake.playerRequests, 4);
        QCOMPARE(fake.visitorFetches, 1);
    }

    void probesStreamOfUnknownLength()
    {
        FakeYouTube fake;
        fake.sendLength = false; // and shorter than the 1 MiB probed
        RedirectingNetwork network(&fake);
        MemoryStore store;
        store.values.insert(u"innertube.visitorData"_s, FixtureVisitor);
        InnerTubeStreamResolver resolver(&network, profiles(fake), &store);

        const auto result = resolve(resolver);
        QVERIFY2(result, result ? "" : qPrintable(result.error().message));
    }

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
        QCOMPARE(r.error().kind, Error::Kind::LoginRequired);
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
        QCOMPARE(parseDuration(u"99999999999:00"), -1); // no overflow
        QCOMPARE(parseDuration(u"9999:00:00"), -1);
        QCOMPARE(parseDuration(u"1:1:1:1"), -1);
        QCOMPARE(parseDuration(u"10:00:00"), 36000);
    }

    void coverUrls()
    {
        QCOMPARE(coverUrl(u"https://yt3.googleusercontent.com/abc=w120-h120-l90-rj"_s),
                 QUrl(u"https://yt3.googleusercontent.com/abc=w360-h360-l90-rj"_s));
        // Other hosts use fixed file names: left alone.
        QCOMPARE(coverUrl(u"https://yt3.googleusercontent.com/abc=w360-h360-l90-rj"_s, 720),
                 QUrl(u"https://yt3.googleusercontent.com/abc=w720-h720-l90-rj"_s));
        QCOMPARE(coverUrl(u"https://i.ytimg.com/vi/abc/hqdefault.jpg"_s), QUrl(u"https://i.ytimg.com/vi/abc/hqdefault.jpg"_s));
        // Only what is fetched over https.
        QCOMPARE(coverUrl(u"file:///etc/hostname"_s), QUrl());
        QCOMPARE(coverUrl(u"http://yt3.googleusercontent.com/abc=w120-h120"_s), QUrl());
        QCOMPARE(coverUrl(u"data:image/png;base64,AAAA"_s), QUrl());
    }

    void playsOnlyWebStreams()
    {
        QJsonObject doc = QJsonDocument::fromJson(fixture("player_ok.json")).object();
        QJsonObject streaming = doc[u"streamingData"_s].toObject();
        QJsonArray formats = streaming[u"adaptiveFormats"_s].toArray();
        for (qsizetype i = 0; i < formats.size(); ++i) {
            QJsonObject format = formats[i].toObject();
            if (format.contains(u"url"_s)) {
                format[u"url"_s] = u"file:///etc/hostname?expire=1800000000"_s;
                formats[i] = format;
            }
        }
        streaming[u"adaptiveFormats"_s] = formats;
        doc[u"streamingData"_s] = streaming;
        const auto manifest = parsePlayerResponse(QJsonDocument(doc).toJson(), u"ios"_s);
        QVERIFY(!manifest);
        QCOMPARE(manifest.error().kind, Error::Kind::NoStreams);
    }

    void cutsOffHugeReplies()
    {
        FakeYouTube fake;
        QNetworkAccessManager network;
        auto future = collect(network.get(QNetworkRequest(fake.url(u"/huge"_s))));
        QVERIFY(QTest::qWaitFor([&] { return future.isFinished(); }, 20'000));
        QVERIFY(!future.result().ok());
        QVERIFY(future.result().body.isEmpty());
        QVERIFY2(future.result().errorString.contains(u"larger"_s), qPrintable(future.result().errorString));
    }

    void albumSearch()
    {
        const QByteArray json = fixture("search_albums.json");
        const auto albums = parseCatalogSearch(json, CatalogItem::Kind::Album);
        QVERIFY2(albums, albums ? "" : qPrintable(albums.error().message));
        QCOMPARE(albums->size(), 3);
        const CatalogItem &first = albums->first();
        QCOMPARE(first.kind, CatalogItem::Kind::Album);
        QCOMPARE(first.id, u"MPREb_K8qWMWVqXGi"_s);
        QCOMPARE(first.title, u"Random Access Memories"_s);
        QCOMPARE(first.subtitle, u"Album · Daft Punk · 2013"_s);
        QVERIFY(first.thumbnail.toString().contains(u"=w360-h360"_s));
        // Asked for the other kind: nothing.
        QVERIFY(parseCatalogSearch(json, CatalogItem::Kind::Artist)->isEmpty());
    }

    void artistSearch()
    {
        const auto artists = parseCatalogSearch(fixture("search_artists.json"), CatalogItem::Kind::Artist);
        QVERIFY(artists);
        QCOMPARE(artists->size(), 3);
        QCOMPARE(artists->first().id, u"UCRr1xG_2WIDs18a6cIiCxeA"_s);
        QCOMPARE(artists->first().title, u"Daft Punk"_s);
        // "Artist • 75.8M monthly audience": the kind goes without saying.
        QVERIFY(artists->first().subtitle.endsWith(u"monthly audience"_s));
        QVERIFY(!artists->first().subtitle.startsWith(u"Artist"_s));
    }

    void albumPage()
    {
        const auto album = parseAlbum(fixture("browse_album.json"), u"MPREb_7ltM34kr0mH"_s);
        QVERIFY2(album, album ? "" : qPrintable(album.error().message));
        QCOMPARE(album->id, u"MPREb_7ltM34kr0mH"_s);
        QCOMPARE(album->title, u"Discovery"_s);
        QCOMPARE(album->type, u"Album"_s);
        QCOMPARE(album->year, u"2001"_s);
        QCOMPARE(album->artists, QStringList{u"Daft Punk"_s});
        QCOMPARE(album->artistId, u"UCRr1xG_2WIDs18a6cIiCxeA"_s);
        QCOMPARE(album->tracks.size(), 3);
        // The rows come bare: album, artist and cover are filled in.
        const Track &first = album->tracks.first();
        QCOMPARE(first.videoId, u"FGBhQbmPwH8"_s);
        QCOMPARE(first.title, u"One More Time"_s);
        QCOMPARE(first.durationSeconds, 321);
        QCOMPARE(first.artists, QStringList{u"Daft Punk"_s});
        QCOMPARE(first.album, u"Discovery"_s);
        QCOMPARE(first.thumbnail, album->thumbnail);
        // Links back to the album and its artist, for "go to".
        QCOMPARE(first.albumId, u"MPREb_7ltM34kr0mH"_s);
        QCOMPARE(first.artistIds, QStringList{u"UCRr1xG_2WIDs18a6cIiCxeA"_s});
        QVERIFY(!parseAlbum("{}", u"x"_s));
    }

    void artistPage()
    {
        const auto artist = parseArtist(fixture("browse_artist.json"), u"UCRr1xG_2WIDs18a6cIiCxeA"_s);
        QVERIFY2(artist, artist ? "" : qPrintable(artist.error().message));
        QCOMPARE(artist->name, u"Daft Punk"_s);
        QVERIFY(artist->description.startsWith(u"Daft Punk were"_s));
        QVERIFY(artist->thumbnail.toString().contains(u"=w360-h360"_s));

        QCOMPARE(artist->topSongs.size(), 3);
        const Track &top = artist->topSongs.first();
        QVERIFY(!top.videoId.isEmpty());
        QVERIFY(top.artists.contains(u"Daft Punk"_s));
        QVERIFY(!top.album.isEmpty()); // from a later column, past the play count
        QVERIFY(!top.artists.join(u' ').contains(u"plays"_s));
        QCOMPARE(top.artistIds.size(), top.artists.size());
        QCOMPARE(top.artistIds.first(), u"UCRr1xG_2WIDs18a6cIiCxeA"_s);
        QVERIFY(top.albumId.startsWith(u"MPRE"_s));
        QVERIFY(artist->songsId.startsWith(u"VL"_s));

        // Videos and live performances are left out.
        QStringList titles;
        for (const Shelf &shelf : artist->shelves) {
            titles.append(shelf.title);
        }
        QCOMPARE(titles, (QStringList{u"Albums"_s, u"Singles & EPs"_s, u"Featured on"_s, u"Playlists by Daft Punk"_s, u"Fans might also like"_s}));
        QCOMPARE(artist->shelves.at(2).items.first().kind, CatalogItem::Kind::Playlist);
        QCOMPARE(artist->shelves.at(2).items.first().subtitle, u"YouTube Music"_s); // no "Playlist ·"
        QCOMPARE(artist->shelves.first().items.first().kind, CatalogItem::Kind::Album);
        QVERIFY(artist->shelves.first().items.first().id.startsWith(u"MPRE"_s));
        QCOMPARE(artist->shelves.last().items.first().kind, CatalogItem::Kind::Artist);
        QVERIFY(!parseArtist("{}", u"x"_s));
    }

    void playlistFollowsContinuations()
    {
        FakeYouTube fake;
        RedirectingNetwork network(&fake);
        YTMusicProvider provider(&network);
        auto future = provider.playlist(u"VLx"_s);
        QTRY_VERIFY(future.isFinished());
        const auto playlist = future.result();
        QVERIFY2(playlist, playlist ? "" : qPrintable(playlist.error().message));
        QCOMPARE(fake.browseRequests, 2);
        QCOMPARE(playlist->id, u"VLx"_s);
        QCOMPARE(playlist->title, u"Top songs"_s); // from the first page only
        QCOMPARE(playlist->tracks.size(), 5); // 3 on the first page, 2 on the last
    }

    void homeFollowsContinuations()
    {
        FakeYouTube fake;
        RedirectingNetwork network(&fake);
        YTMusicProvider provider(&network);
        auto future = provider.home();
        QTRY_VERIFY(future.isFinished());
        const auto home = future.result();
        QVERIFY2(home, home ? "" : qPrintable(home.error().message));
        QCOMPARE(fake.homeRequests, 3);
        // The charts first: the songs of the trending one, then its shelves.
        const Shelf &trending = home->at(0);
        QCOMPARE(trending.title, u"Trending 20 Brazil"_s);
        QVERIFY(trending.items.isEmpty());
        QCOMPARE(trending.tracks.size(), 5); // the fake's playlist, over two pages
        QCOMPARE(home->at(1).title, u"Video charts"_s);
        QCOMPARE(home->at(1).items.size(), 3);
        QCOMPARE(home->at(2).title, u"Top artists"_s);
        QCOMPARE(home->at(2).items.first().kind, CatalogItem::Kind::Artist);
        QVERIFY(home->at(2).items.first().id.startsWith(u"UC"_s));
        // Podcasts are left out: nothing we can open.
        QCOMPARE(home->size(), 3 + 8); // then two home shelves on the first page, three on each other
        const Shelf &first = home->at(3);
        QCOMPARE(first.title, u"Happy New Year! 🎉"_s);
        QCOMPARE(first.items.size(), 2);
        QCOMPARE(first.items.first().kind, CatalogItem::Kind::Playlist);
        QVERIFY(first.items.first().id.startsWith(u"VL"_s));
        QVERIFY(first.tracks.isEmpty());
        const Shelf &songs = home->at(5);
        QCOMPARE(songs.title, u"Song mixes"_s);
        QVERIFY(songs.items.isEmpty());
        QCOMPARE(songs.tracks.size(), 2);
        QCOMPARE(songs.tracks.first().videoId, u"JseJETvMtHY"_s);
        QCOMPARE(songs.tracks.first().artists, QStringList{u"Bad Bunny"_s}); // not "1.1B plays"
        QVERIFY(!songs.tracks.first().thumbnail.isEmpty());
        const Shelf &albums = home->at(7);
        QCOMPARE(albums.title, u"New releases"_s);
        QCOMPARE(albums.items.first().kind, CatalogItem::Kind::Album);
        QVERIFY(albums.items.first().subtitle.startsWith(u"Album · "_s));
    }

    void homeKeepsWhatCameBeforeABrokenPage()
    {
        FakeYouTube fake;
        fake.failHomeContinuation = true;
        RedirectingNetwork network(&fake);
        YTMusicProvider provider(&network);
        auto future = provider.home();
        QTRY_VERIFY(future.isFinished());
        QVERIFY(future.result());
        QCOMPARE(future.result()->size(), 3 + 2);
    }

    void homeWithoutCharts()
    {
        FakeYouTube fake;
        fake.failCharts = true;
        RedirectingNetwork network(&fake);
        YTMusicProvider provider(&network);
        auto future = provider.home();
        QTRY_VERIFY(future.isFinished());
        QVERIFY(future.result());
        QCOMPARE(future.result()->size(), 8);
        QCOMPARE(future.result()->first().title, u"Happy New Year! 🎉"_s);
    }

    void homeWithoutShelves()
    {
        QVERIFY(!parseHomePage("not json"));
        QVERIFY(parseHomePage("{}"));
        QVERIFY(parseHomePage("{}")->shelves.isEmpty());
        // A shelf of what we cannot show is left out.
        const auto page = parseHomePage(R"({"contents": {"sectionListRenderer": {"contents": [
            {"musicCarouselShelfRenderer": {"header": {"musicCarouselShelfBasicHeaderRenderer": {"title": {"runs": [{"text": "X"}]}}},
                                            "contents": [{"musicTwoRowItemRenderer": {"title": {"runs": [{"text": "?"}]}}}]}},
            {"musicTastebuilderShelfRenderer": {}}]}}})");
        QVERIFY(page);
        QVERIFY(page->shelves.isEmpty());
    }

    void playlistFailsOnABrokenPage()
    {
        FakeYouTube fake;
        fake.failContinuation = true;
        RedirectingNetwork network(&fake);
        YTMusicProvider provider(&network);
        auto future = provider.playlist(u"VLx"_s);
        QTRY_VERIFY(future.isFinished());
        // Not the first page alone: it would pass for the whole list.
        QVERIFY(!future.result());
    }

    void playlistFailsOnAPageItCannotRead()
    {
        // Rows, but none we can read: the format changed. Not an empty list,
        // which would empty a saved copy.
        QVERIFY(!parsePlaylistPage(R"({"contents": [{"musicResponsiveListItemRenderer": {"x": 1}}]})"));
        QVERIFY(parsePlaylistPage(R"({"contents": []})")); // no rows: fine
        // No header on the first page: not the page we know.
        FakeYouTube fake;
        fake.headerlessPlaylist = true;
        RedirectingNetwork network(&fake);
        YTMusicProvider provider(&network);
        auto future = provider.playlist(u"VLx"_s);
        QTRY_VERIFY(future.isFinished());
        QVERIFY(!future.result());
    }

    void playlistSaysWhenCut()
    {
        FakeYouTube fake;
        fake.endlessPlaylist = true;
        RedirectingNetwork network(&fake);
        YTMusicProvider provider(&network);
        auto future = provider.playlist(u"VLx"_s);
        QTRY_VERIFY_WITH_TIMEOUT(future.isFinished(), 20'000);
        const auto playlist = future.result();
        QVERIFY(playlist);
        QCOMPARE(fake.browseRequests, 20);
        QVERIFY(!playlist->complete);

        FakeYouTube whole;
        RedirectingNetwork wholeNetwork(&whole);
        YTMusicProvider wholeProvider(&wholeNetwork);
        auto wholeFuture = wholeProvider.playlist(u"VLx"_s);
        QTRY_VERIFY(wholeFuture.isFinished());
        QVERIFY(wholeFuture.result()->complete);
    }

    void playlistSearchPutsTheServiceFirst()
    {
        FakeYouTube fake;
        RedirectingNetwork network(&fake);
        YTMusicProvider provider(&network);
        auto future = provider.searchCatalog(u"daft punk"_s, CatalogItem::Kind::Playlist);
        QTRY_VERIFY(future.isFinished());
        const auto items = future.result();
        QVERIFY2(items, items ? "" : qPrintable(items.error().message));
        QCOMPARE(items->size(), 6); // 3 + 3
        QCOMPARE(items->first().kind, CatalogItem::Kind::Playlist);
        QCOMPARE(items->first().id, u"VLRDCLAK5uy_n20FRYQXNt1p1wS55Nj2r14IouO5weaYU"_s);
        QCOMPARE(items->first().title, u"Presenting Daft Punk"_s);
        QCOMPARE(items->first().subtitle, u"YouTube Music · 25 songs"_s);
        QVERIFY(items->at(3).id.startsWith(u"VLPL"_s)); // then users'
    }

    void playlistSearchKeepsMostOfTheServiceLast()
    {
        // A dozen of the service's own, mostly loosely related: only its best
        // few go before users' playlists.
        FakeYouTube fake;
        fake.featuredCopies = 2;
        RedirectingNetwork network(&fake);
        YTMusicProvider provider(&network);
        auto future = provider.searchCatalog(u"daft punk"_s, CatalogItem::Kind::Playlist);
        QTRY_VERIFY(future.isFinished());
        const auto items = future.result();
        QVERIFY(items);
        QCOMPARE(items->size(), 9); // 6 featured + 3 community
        QVERIFY(items->at(2).id.startsWith(u"VLRDCLAK"_s));
        QVERIFY(items->at(3).id.startsWith(u"VLPL"_s));
        QVERIFY(items->at(5).id.startsWith(u"VLPL"_s));
        QVERIFY(items->at(6).id.startsWith(u"VLRDCLAK"_s));
    }

    void playlistSearchSurvivesOneFailure()
    {
        FakeYouTube fake;
        fake.failFeaturedSearch = true;
        RedirectingNetwork network(&fake);
        YTMusicProvider provider(&network);
        auto future = provider.searchCatalog(u"daft punk"_s, CatalogItem::Kind::Playlist);
        QTRY_VERIFY(future.isFinished());
        QVERIFY(future.result());
        QCOMPARE(future.result()->size(), 3);
    }

    void watchNextLinksTheSong()
    {
        const auto track = parseWatchNext(fixture("next_song.json"), u"iQiYni9iBKk"_s);
        QVERIFY(track.has_value());
        QCOMPARE(track->title, u"O Que Essa Moça Fez Aqui"_s);
        QCOMPARE(track->artists, QStringList{u"João Carreiro"_s});
        QCOMPARE(track->artistIds, QStringList{u"UCdUeFoQAOsoPiC70MNOHfjw"_s});
        QCOMPARE(track->album, u"Coletânea - Só As Antigas - Relembrando As Minhas Composições"_s);
        QCOMPARE(track->albumId, u"MPREb_2XgFnWHye4Y"_s);
        QCOMPARE(track->durationSeconds, 225);
        QVERIFY(!track->thumbnail.isEmpty());

        // Not in the queue (unplayable): no stand-in.
        QVERIFY(!parseWatchNext(fixture("next_song.json"), u"other"_s));
        QVERIFY(!parseWatchNext("not json", u"iQiYni9iBKk"_s));
    }

    void lyricsOfTheService()
    {
        QCOMPARE(parseLyricsBrowseId(fixture("next_lyrics_tab.json")), u"MPLYt_2XgFnWHye4Y-7"_s);
        // No lyrics: the tab is there, unselectable.
        QJsonDocument doc = QJsonDocument::fromJson(fixture("next_lyrics_tab.json"));
        QByteArray json = doc.toJson();
        json.replace("\"title\": \"Lyrics\"", "\"title\": \"Lyrics\", \"unselectable\": true");
        QVERIFY(parseLyricsBrowseId(json).isEmpty());
        QVERIFY(parseLyricsBrowseId(fixture("next_song.json")).isEmpty());

        const auto lyrics = parseLyricsPage(fixture("browse_lyrics.json"));
        QVERIFY(lyrics.has_value());
        QVERIFY(lyrics->synced.isEmpty());
        QVERIFY(lyrics->plain.startsWith(u"First line of the song\nSecond line"_s));
        QVERIFY(!lyrics->plain.contains(u'\r'));
        QCOMPARE(lyrics->source, u"Source: LyricFind"_s);
        QVERIFY(parseLyricsPage("{\"contents\": {}}")->isEmpty());
    }

    void playlistHeader()
    {
        const auto page = parsePlaylistPage(fixture("browse_featured_playlist.json"));
        QVERIFY2(page, page ? "" : qPrintable(page.error().message));
        QCOMPARE(page->playlist.title, u"Presenting Daft Punk"_s);
        QCOMPARE(page->playlist.author, u"YouTube Music"_s);
        QCOMPARE(page->playlist.description, u"The most played hits and essential tracks."_s);
        QCOMPARE(page->playlist.info, u"25 songs · 1 hour, 49 minutes"_s);
        QVERIFY(page->playlist.thumbnail.toString().contains(u"=w360-h360"_s));
        QCOMPARE(page->tracks.size(), 3);
        QVERIFY(page->continuation.isEmpty());
        // Covers of users' playlists come as "=s1200".
        QCOMPARE(coverUrl(u"https://yt3/x=s1200"_s, 544), QUrl(u"https://yt3/x=s544"_s));
        QCOMPARE(coverUrl(u"https://yt3/x=s48-c-k"_s, 96), QUrl(u"https://yt3/x=s96-c-k"_s));
    }

    void playlistPages()
    {
        const auto first = parsePlaylistPage(fixture("browse_playlist.json"));
        QVERIFY2(first, first ? "" : qPrintable(first.error().message));
        QCOMPARE(first->tracks.size(), 3);
        QVERIFY(!first->continuation.isEmpty());
        const Track &crush = first->tracks.first();
        QCOMPARE(crush.title, u"Instant Crush (feat. Julian Casablancas)"_s);
        QCOMPARE(crush.artists, (QStringList{u"Daft Punk"_s, u"Julian Casablancas"_s}));
        QCOMPARE(crush.artistIds, (QStringList{u"UCRr1xG_2WIDs18a6cIiCxeA"_s, u"UCWhpbdGLnR8XtXLr0yl2nYA"_s}));
        QCOMPARE(crush.album, u"Random Access Memories"_s);
        QCOMPARE(crush.albumId, u"MPREb_K8qWMWVqXGi"_s);
        QVERIFY(crush.durationSeconds > 0);

        const auto last = parsePlaylistPage(fixture("browse_playlist_continuation.json"));
        QVERIFY(last);
        QCOMPARE(last->tracks.size(), 2);
        QCOMPARE(last->tracks.first().title, u"Digital Love (Boris Dlugosch Remix)"_s);
        QVERIFY(last->continuation.isEmpty()); // the last page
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
