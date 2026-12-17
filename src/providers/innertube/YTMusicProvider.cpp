#include "YTMusicProvider.h"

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
// Search params blob for the "Songs" filter (ytmusicapi / Harmony getSearchParams).
constexpr auto SongsFilter = "EgWKAQIIAWoMEA4QChADEAQQCRAF";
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

QFuture<Result<TrackList>> YTMusicProvider::searchSongs(const QString &query)
{
    const QJsonObject body{
        {u"context"_s, context()},
        {u"query"_s, query},
        {u"params"_s, QString::fromLatin1(SongsFilter)},
    };

    return collect(m_network->post(request(u"search"), QJsonDocument(body).toJson(QJsonDocument::Compact)))
        .then(this, [](const HttpResponse &response) -> Result<TrackList> {
            if (!response.ok()) {
                return fail(Error::Kind::Network, u"search HTTP %1 %2"_s.arg(response.status).arg(response.errorString));
            }
            return parseSongSearch(response.body);
        });
}

QUrl YTMusicProvider::coverAtSize(const QUrl &cover, int size) const
{
    return coverUrl(cover.toString(QUrl::FullyEncoded), size);
}

} // namespace DarkMusic::InnerTube
