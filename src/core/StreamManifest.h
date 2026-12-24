// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QUrl>

#include <optional>

namespace DarkMusic
{

struct AudioStream {
    enum class Codec { Opus, Aac, Other };

    int itag = 0;
    QString mimeType; //!< e.g. audio/webm; codecs="opus"
    Codec codec = Codec::Other;
    int bitrate = 0; //!< bits per second
    qint64 contentLength = 0;
    double loudnessDb = 0.0;
    QUrl url;
};

struct StreamManifest {
    QString videoId;
    QString source; //!< which backend/client produced it, for diagnostics
    QDateTime expiresAt; //!< invalid when unknown
    QList<AudioStream> audio;

    enum class Quality { High, Low };

    //! Picks a stream: Opus preferred (251/250 high, 249 low), AAC as fallback.
    std::optional<AudioStream> pick(Quality quality, bool preferAac = false) const;

    bool isExpired(const QDateTime &now = QDateTime::currentDateTimeUtc()) const;
};

//! Reads the `expire=` unix timestamp that googlevideo URLs carry.
QDateTime expiryFromUrl(const QUrl &url);

} // namespace DarkMusic
