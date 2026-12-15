#include "InnerTubeStreamResolver.h"

#include "Http.h"
#include "PlayerResponse.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QPromise>

using namespace Qt::StringLiterals;

namespace DarkMusic::InnerTube
{

namespace
{
constexpr int TimeoutMs = 15000;

template<typename T>
void finish(const std::shared_ptr<QPromise<T>> &promise, T value)
{
    promise->addResult(std::move(value));
    promise->finish();
}
}

InnerTubeStreamResolver::InnerTubeStreamResolver(QNetworkAccessManager *network,
                                                 QList<ClientProfile> profiles,
                                                 KeyValueStore *store,
                                                 QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_visitorData(new VisitorData(network, store, this))
    , m_profiles(std::move(profiles))
{
}

QFuture<Result<StreamManifest>> InnerTubeStreamResolver::resolve(const QString &videoId)
{
    auto promise = std::make_shared<Promise>();
    promise->start();
    tryProfile(videoId, 0, promise, std::make_shared<QStringList>());
    return promise->future();
}

void InnerTubeStreamResolver::tryProfile(const QString &videoId,
                                         qsizetype index,
                                         std::shared_ptr<Promise> promise,
                                         std::shared_ptr<QStringList> errors)
{
    while (index < m_profiles.size() && !m_profiles[index].enabled) {
        ++index;
    }
    if (index >= m_profiles.size()) {
        finish<Result<StreamManifest>>(promise, fail(Error::Kind::NoStreams, u"all clients failed: "_s + errors->join(u"; "_s)));
        return;
    }

    const ClientProfile &profile = m_profiles[index];
    resolveWith(videoId, profile).then(this, [this, videoId, index, promise, errors, id = profile.id](Result<StreamManifest> result) {
        if (result) {
            finish(promise, std::move(result));
        } else {
            errors->append(id + u": "_s + result.error().message);
            tryProfile(videoId, index + 1, promise, errors);
        }
    });
}

QFuture<Result<StreamManifest>> InnerTubeStreamResolver::resolveWith(const QString &videoId, const ClientProfile &profile)
{
    auto promise = std::make_shared<Promise>();
    promise->start();
    m_visitorData->get().then(this, [this, videoId, profile, promise](const QString &visitorData) {
        requestPlayer(videoId, profile, visitorData, promise);
    });
    return promise->future();
}

void InnerTubeStreamResolver::requestPlayer(const QString &videoId,
                                            const ClientProfile &profile,
                                            const QString &visitorData,
                                            std::shared_ptr<Promise> promise)
{
    QJsonObject client = profile.client;
    client.insert(u"hl"_s, u"en"_s);
    client.insert(u"gl"_s, u"US"_s);
    client.insert(u"timeZone"_s, u"UTC"_s);
    client.insert(u"utcOffsetMinutes"_s, 0);
    if (!visitorData.isEmpty()) {
        client.insert(u"visitorData"_s, visitorData);
    }

    const QJsonObject body{
        {u"context"_s, QJsonObject{{u"client"_s, client}}},
        {u"videoId"_s, videoId},
        {u"contentCheckOk"_s, true},
        {u"racyCheckOk"_s, true},
    };

    QNetworkRequest request(profile.url);
    request.setTransferTimeout(TimeoutMs);
    request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    request.setHeader(QNetworkRequest::UserAgentHeader, profile.userAgent);
    request.setRawHeader("X-Youtube-Client-Name", profile.clientName().toUtf8());
    request.setRawHeader("X-Youtube-Client-Version", profile.clientVersion().toUtf8());
    request.setRawHeader("Origin", "https://www.youtube.com");
    if (!visitorData.isEmpty()) {
        request.setRawHeader("X-Goog-Visitor-Id", visitorData.toUtf8());
    }

    collect(m_network->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact)))
        .then(this, [this, promise, profile](const HttpResponse &response) {
            if (!response.ok()) {
                finish<Result<StreamManifest>>(promise,
                                               fail(Error::Kind::Network, u"player HTTP %1 %2"_s.arg(response.status).arg(response.errorString)));
                return;
            }
            auto manifest = parsePlayerResponse(response.body, profile.id);
            if (!manifest) {
                finish(promise, std::move(manifest));
                return;
            }
            probe(std::move(*manifest), profile, promise);
        });
}

// Some clients hand out URLs that serve the first ~512 KiB and then answer 403
// (IOS without a PO token, for instance). The start of the file proves nothing,
// so ask for the last two bytes of the stream we'd actually play.
void InnerTubeStreamResolver::probe(StreamManifest manifest, const ClientProfile &profile, std::shared_ptr<Promise> promise)
{
    const AudioStream stream = manifest.pick(StreamManifest::Quality::High).value_or(manifest.audio.last());
    const qint64 end = stream.contentLength > 2 ? stream.contentLength - 1 : (1 << 20) + 1;

    QNetworkRequest request(stream.url);
    request.setTransferTimeout(TimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader, profile.userAgent);
    request.setRawHeader("Range", "bytes=" + QByteArray::number(end - 1) + '-' + QByteArray::number(end));

    collect(m_network->get(request)).then(this, [promise, manifest = std::move(manifest)](const HttpResponse &response) mutable {
        if (response.ok()) {
            finish<Result<StreamManifest>>(promise, std::move(manifest));
        } else {
            finish<Result<StreamManifest>>(promise, fail(Error::Kind::NoStreams, u"stream probe HTTP %1"_s.arg(response.status)));
        }
    });
}

} // namespace DarkMusic::InnerTube
