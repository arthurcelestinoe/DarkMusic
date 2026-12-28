// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PlayerResponse.h"

#include "Http.h"
#include "JsonPath.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace DarkMusic::InnerTube
{

static AudioStream::Codec codecOf(const QString &mimeType)
{
    if (mimeType.contains(u"opus"_s)) {
        return AudioStream::Codec::Opus;
    }
    if (mimeType.contains(u"mp4a"_s)) {
        return AudioStream::Codec::Aac;
    }
    return AudioStream::Codec::Other;
}

// YouTube serves a request without a range at about 30 KB/s, barely faster than
// the music plays. Android's MediaPlayer sends no Range header when it starts at
// the beginning, so ask for the range in the URL. A Range header still works on
// top of it.
static QUrl unthrottled(const QString &url)
{
    QUrl result(url);
    QUrlQuery query(result);
    if (!query.hasQueryItem(u"range"_s)) {
        query.addQueryItem(u"range"_s, u"0-"_s);
        result.setQuery(query);
    }
    return result;
}

Result<StreamManifest> parsePlayerResponse(const QByteArray &json, const QString &source)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (!doc.isObject()) {
        return fail(Error::Kind::Parse, u"invalid player response: "_s + error.errorString());
    }
    const QJsonValue root = doc.object();

    const QString status = at(root, u"playabilityStatus.status").toString();
    if (status != u"OK"_s) {
        const QString reason = at(root, u"playabilityStatus.reason").toString();
        // LOGIN_REQUIRED is also YouTube's bot check, which a fresh visitorData
        // may get past.
        return fail(status == u"LOGIN_REQUIRED"_s ? Error::Kind::LoginRequired : Error::Kind::Unplayable,
                    status.isEmpty() ? u"no playabilityStatus in response"_s : (reason.isEmpty() ? status : status + u": "_s + reason));
    }

    StreamManifest manifest;
    manifest.videoId = at(root, u"videoDetails.videoId").toString();
    manifest.source = source;
    const double loudness = at(root, u"playerConfig.audioConfig.loudnessDb").toDouble();

    int ciphered = 0;
    for (const QJsonValue &format : at(root, u"streamingData.adaptiveFormats").toArray()) {
        const QString mimeType = format[u"mimeType"_s].toString();
        if (!mimeType.startsWith(u"audio/"_s)) {
            continue;
        }
        const QString url = format[u"url"_s].toString();
        if (url.isEmpty()) {
            ciphered += format[u"signatureCipher"_s].isString() ? 1 : 0;
            continue;
        }

        if (!isWebUrl(QUrl(url))) {
            continue;
        }

        AudioStream stream;
        stream.itag = format[u"itag"_s].toInt();
        stream.mimeType = mimeType;
        stream.codec = codecOf(mimeType);
        stream.bitrate = format[u"bitrate"_s].toInt();
        stream.contentLength = format[u"contentLength"_s].toString().toLongLong();
        stream.loudnessDb = loudness;
        stream.url = unthrottled(url);
        manifest.audio.append(std::move(stream));
    }

    if (manifest.audio.isEmpty()) {
        return fail(Error::Kind::NoStreams,
                    ciphered > 0 ? u"%1 audio streams need signature deciphering (not supported yet)"_s.arg(ciphered)
                                 : u"no audio streams in response"_s);
    }

    std::ranges::sort(manifest.audio, {}, &AudioStream::bitrate);
    manifest.expiresAt = expiryFromUrl(manifest.audio.first().url);
    return manifest;
}

} // namespace DarkMusic::InnerTube
