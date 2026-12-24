#include "YTMusicProvider.h"

#include "CatalogParser.h"
#include "Http.h"
#include "SearchParser.h"

#include <QDate>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QPromise>

using namespace Qt::StringLiterals;

namespace DarkMusic::InnerTube
{

namespace
{
// Search params blobs for the filters (ytmusicapi get_search_params,
// Harmony getSearchParams): "EgWKAQ" + filter + "AWoMEA4QChADEAQQCRAF".
constexpr auto SongsFilter = "EgWKAQIIAWoMEA4QChADEAQQCRAF";
constexpr auto AlbumsFilter = "EgWKAQIYAWoMEA4QChADEAQQCRAF";
constexpr auto ArtistsFilter = "EgWKAQIgAWoMEA4QChADEAQQCRAF";
// Enough for any artist's songs (a few hundred); bounds a list that never ends.
constexpr int MaxPlaylistPages = 20;
constexpr auto UserAgent = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";
}

YTMusicProvider::YTMusicProvider(QNetworkAccessManager *network, QObject *parent)
    : QObject(parent)
    , m_network(network)
{
}

QJsonObject YTMusicProvider::context() const
{
    // WEB_REMIX accepts a version derived from today's date, so it never goes stale.
    const QString version = u"1.%1.01.00"_s.arg(QDate::currentDate().toString(u"yyyyMMdd"_s));
    return QJsonObject{{u"client"_s,
                        QJsonObject{
                            {u"clientName"_s, u"WEB_REMIX"_s},
                            {u"clientVersion"_s, version},
                            {u"hl"_s, u"en"_s},
                            {u"gl"_s, u"US"_s},
                        }}};
}

QNetworkRequest YTMusicProvider::request(QStringView endpoint) const
{
    QNetworkRequest request(QUrl(u"https://music.youtube.com/youtubei/v1/"_s + endpoint + u"?prettyPrint=false"_s));
    request.setTransferTimeout(15000);
    request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    request.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(UserAgent));
    request.setRawHeader("Origin", "https://music.youtube.com");
    request.setRawHeader("Cookie", "CONSENT=YES+1");
    return request;
}

QFuture<Result<QByteArray>> YTMusicProvider::post(QStringView endpoint, QJsonObject body)
{
    body.insert(u"context"_s, context());
    return collect(m_network->post(request(endpoint), QJsonDocument(body).toJson(QJsonDocument::Compact)))
        .then(this, [endpoint = endpoint.toString()](const HttpResponse &response) -> Result<QByteArray> {
            if (!response.ok()) {
                return fail(Error::Kind::Network, u"%1 HTTP %2 %3"_s.arg(endpoint).arg(response.status).arg(response.errorString));
            }
            return response.body;
        });
}

QFuture<Result<TrackList>> YTMusicProvider::searchSongs(const QString &query)
{
    return post(u"search", {{u"query"_s, query}, {u"params"_s, QString::fromLatin1(SongsFilter)}})
        .then(this, [](const Result<QByteArray> &body) -> Result<TrackList> {
            return body.and_then(parseSongSearch);
        });
}

QFuture<Result<CatalogItemList>> YTMusicProvider::searchCatalog(const QString &query, CatalogItem::Kind kind)
{
    const auto filter = kind == CatalogItem::Kind::Album ? AlbumsFilter : ArtistsFilter;
    return post(u"search", {{u"query"_s, query}, {u"params"_s, QString::fromLatin1(filter)}})
        .then(this, [kind](const Result<QByteArray> &body) -> Result<CatalogItemList> {
            return body.and_then([kind](const QByteArray &json) {
                return parseCatalogSearch(json, kind);
            });
        });
}

QFuture<Result<Album>> YTMusicProvider::album(const QString &id)
{
    return post(u"browse", {{u"browseId"_s, id}}).then(this, [id](const Result<QByteArray> &body) -> Result<Album> {
        return body.and_then([&id](const QByteArray &json) {
            return parseAlbum(json, id);
        });
    });
}

QFuture<Result<Artist>> YTMusicProvider::artist(const QString &id)
{
    return post(u"browse", {{u"browseId"_s, id}}).then(this, [id](const Result<QByteArray> &body) -> Result<Artist> {
        return body.and_then([&id](const QByteArray &json) {
            return parseArtist(json, id);
        });
    });
}

struct YTMusicProvider::PlaylistFetch {
    QPromise<Result<TrackList>> promise;
    TrackList tracks;
    int pages = 0;
};

QFuture<Result<TrackList>> YTMusicProvider::playlistTracks(const QString &id)
{
    auto fetch = std::make_shared<PlaylistFetch>();
    fetch->promise.start();
    QFuture<Result<TrackList>> future = fetch->promise.future();
    fetchPlaylistPage({{u"browseId"_s, id}}, std::move(fetch));
    return future;
}

void YTMusicProvider::fetchPlaylistPage(QJsonObject body, std::shared_ptr<PlaylistFetch> fetch)
{
    post(u"browse", std::move(body)).then(this, [this, fetch](const Result<QByteArray> &response) {
        const auto page = response.and_then(parsePlaylistPage);
        if (!page) {
            // Half a list would pass for all of it: fail instead.
            fetch->promise.addResult(Result<TrackList>(std::unexpected(page.error())));
            fetch->promise.finish();
            return;
        }
        fetch->tracks.append(page->tracks);
        if (!page->continuation.isEmpty() && ++fetch->pages < MaxPlaylistPages) {
            fetchPlaylistPage({{u"continuation"_s, page->continuation}}, fetch);
            return;
        }
        fetch->promise.addResult(Result<TrackList>(std::move(fetch->tracks)));
        fetch->promise.finish();
    });
}

QUrl YTMusicProvider::coverAtSize(const QUrl &cover, int size) const
{
    return coverUrl(cover.toString(QUrl::FullyEncoded), size);
}

} // namespace DarkMusic::InnerTube
