// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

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

void InnerTubeStreamResolver::setNetwork(QNetworkAccessManager *network)
{
    m_network = network;
    m_visitorData->setNetwork(network);
}

// One resolve(): every client in turn, all with the same visitorData.
struct InnerTubeStreamResolver::Attempt {
    QString videoId;
    std::shared_ptr<Promise> promise;
    QString visitorData;
    QStringList errors;
    bool loginRequired = false; //!< a client answered with the bot check
    bool renewed = false; //!< already started over with a new visitorData
    bool answered = false; //!< a client got past the network: not just offline
};

QFuture<Result<StreamManifest>> InnerTubeStreamResolver::resolve(const QString &videoId)
{
    auto attempt = std::make_shared<Attempt>();
    attempt->videoId = videoId;
    attempt->promise = std::make_shared<Promise>();
    attempt->promise->start();
    start(attempt);
    return attempt->promise->future();
}

void InnerTubeStreamResolver::start(std::shared_ptr<Attempt> attempt)
{
    m_visitorData->get().then(this, [this, attempt](const QString &visitorData) {
        attempt->visitorData = visitorData;
        tryProfile(attempt, 0);
    });
}

void InnerTubeStreamResolver::tryProfile(std::shared_ptr<Attempt> attempt, qsizetype index)
{
    while (index < m_profiles.size() && !m_profiles[index].enabled) {
        ++index;
    }
    if (index >= m_profiles.size()) {
        // The visitorData is kept for 30 days, and YouTube may stop accepting
        // it before then. Try once with a new one. (Age-restricted videos
        // also answer LOGIN_REQUIRED and cost one needless renewal.)
        if (attempt->loginRequired && !attempt->renewed && !attempt->visitorData.isEmpty()) {
            attempt->renewed = true;
            attempt->loginRequired = false;
            attempt->errors.append(u"renewing visitorData"_s);
            m_visitorData->invalidate(attempt->visitorData);
            start(attempt);
            return;
        }
        // Offline is not the track's fault: the player waits for the network
        // instead of going on to the next track.
        finish<Result<StreamManifest>>(attempt->promise,
                                       fail(attempt->answered ? Error::Kind::NoStreams : Error::Kind::Network,
                                            u"all clients failed: "_s + attempt->errors.join(u"; "_s)));
        return;
    }

    const ClientProfile &profile = m_profiles[index];
    request(attempt->videoId, profile, attempt->visitorData)
        .then(this, [this, attempt, index, id = profile.id](Result<StreamManifest> result) {
            if (result) {
                finish(attempt->promise, std::move(result));
                return;
            }
            attempt->loginRequired = attempt->loginRequired || result.error().kind == Error::Kind::LoginRequired;
            attempt->answered = attempt->answered || result.error().kind != Error::Kind::Network;
            attempt->errors.append(id + u": "_s + result.error().message);
            tryProfile(attempt, index + 1);
        });
}

QFuture<Result<StreamManifest>> InnerTubeStreamResolver::resolveWith(const QString &videoId, const ClientProfile &profile)
{
    return m_visitorData->get().then(this, [this, videoId, profile](const QString &visitorData) {
        return request(videoId, profile, visitorData);
    }).unwrap();
}

QFuture<Result<StreamManifest>> InnerTubeStreamResolver::request(const QString &videoId, const ClientProfile &profile, const QString &visitorData)
{
    auto promise = std::make_shared<Promise>();
    promise->start();
    requestPlayer(videoId, profile, visitorData, promise);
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
        .then(this, [this, promise, profile, videoId](const HttpResponse &response) {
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
            // YouTube answers for another video at times (yt-dlp: "got player
            // responses for video X instead of Y", seen with blocked IPs). Played,
            // it would be the wrong song, then saved under this one's id.
            if (!manifest->videoId.isEmpty() && manifest->videoId != videoId) {
                finish<Result<StreamManifest>>(promise,
                                               fail(Error::Kind::NoStreams, u"answer for video %1 instead"_s.arg(manifest->videoId)));
                return;
            }
            manifest->videoId = videoId;
            probe(std::move(*manifest), profile, promise);
        });
}

// Some clients hand out URLs that serve the first ~512 KiB and then answer 403
// (IOS without a PO token, for instance). The start of the file proves nothing,
// so ask for the last two bytes of the stream we'd actually play.
void InnerTubeStreamResolver::probe(StreamManifest manifest, const ClientProfile &profile, std::shared_ptr<Promise> promise)
{
    const AudioStream stream = manifest.pick(StreamManifest::Quality::High).value_or(manifest.audio.last());
    // Length unknown: look past the first MiB instead.
    const bool knownLength = stream.contentLength > 2;
    const qint64 end = knownLength ? stream.contentLength - 1 : (1 << 20) + 1;

    QNetworkRequest request(stream.url);
    request.setTransferTimeout(TimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader, profile.userAgent);
    request.setRawHeader("Range", "bytes=" + QByteArray::number(end - 1) + '-' + QByteArray::number(end));

    collect(m_network->get(request)).then(this, [promise, knownLength, manifest = std::move(manifest)](const HttpResponse &response) mutable {
        // 416 there only means the stream is shorter than that; a refused URL
        // answers 403.
        if (response.ok() || (!knownLength && response.status == 416)) {
            finish<Result<StreamManifest>>(promise, std::move(manifest));
        } else if (response.status == 0) {
            finish<Result<StreamManifest>>(promise, fail(Error::Kind::Network, u"stream probe: %1"_s.arg(response.errorString)));
        } else {
            finish<Result<StreamManifest>>(promise, fail(Error::Kind::NoStreams, u"stream probe HTTP %1"_s.arg(response.status)));
        }
    });
}

} // namespace DarkMusic::InnerTube
