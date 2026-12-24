// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "StreamManifest.h"

#include <QTimeZone>
#include <QUrlQuery>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace DarkMusic
{

std::optional<AudioStream> StreamManifest::pick(Quality quality, bool preferAac) const
{
    if (audio.isEmpty()) {
        return std::nullopt;
    }

    // Same preference order Harmony Music uses, expressed as data.
    static const QList<int> highOpus{251, 250, 140, 249, 139};
    static const QList<int> lowOpus{249, 250, 139, 251, 140};
    static const QList<int> highAac{140, 139, 251, 250, 249};
    static const QList<int> lowAac{139, 140, 249, 250, 251};

    const QList<int> &order = quality == Quality::High ? (preferAac ? highAac : highOpus) //
                                                       : (preferAac ? lowAac : lowOpus);

    for (int itag : order) {
        const auto it = std::ranges::find(audio, itag, &AudioStream::itag);
        if (it != audio.end()) {
            return *it;
        }
    }

    // Unknown itags only: take the highest or lowest bitrate.
    const auto byBitrate = [](const AudioStream &a, const AudioStream &b) {
        return a.bitrate < b.bitrate;
    };
    return quality == Quality::High ? *std::ranges::max_element(audio, byBitrate) //
                                    : *std::ranges::min_element(audio, byBitrate);
}

bool StreamManifest::isExpired(const QDateTime &now) const
{
    // Treat "expires within a minute" as expired: playback needs some slack.
    return expiresAt.isValid() && expiresAt.addSecs(-60) <= now;
}

QDateTime expiryFromUrl(const QUrl &url)
{
    bool ok = false;
    const qint64 epoch = QUrlQuery(url).queryItemValue(u"expire"_s).toLongLong(&ok);
    return ok ? QDateTime::fromSecsSinceEpoch(epoch, QTimeZone::UTC) : QDateTime();
}

} // namespace DarkMusic
