// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "LrcLibParser.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <cmath>

using namespace Qt::StringLiterals;

namespace DarkMusic::LrcLib
{

namespace
{
//! Seconds a record may differ from the song: LRCLIB's own /api/get allows 2.
constexpr double DurationTolerance = 3;

Lyrics fromRecord(const QJsonObject &record)
{
    Lyrics lyrics;
    lyrics.synced = parseLrc(record[u"syncedLyrics"_s].toString());
    lyrics.plain = record[u"plainLyrics"_s].toString();
    lyrics.instrumental = record[u"instrumental"_s].toBool();
    if (!lyrics.isEmpty() || lyrics.instrumental) {
        lyrics.source = u"LRCLIB"_s;
    }
    return lyrics;
}
}

Result<Lyrics> parseRecord(const QByteArray &json)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject()) {
        return fail(Error::Kind::Parse, u"invalid LRCLIB record"_s);
    }
    return fromRecord(doc.object());
}

Result<Lyrics> pickFromSearch(const QByteArray &json, int durationSeconds)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) {
        return fail(Error::Kind::Parse, u"invalid LRCLIB search results"_s);
    }
    std::optional<Lyrics> plainOnly;
    for (const QJsonValue &value : doc.array()) {
        const QJsonObject record = value.toObject();
        if (durationSeconds > 0 && std::abs(record[u"duration"_s].toDouble() - durationSeconds) > DurationTolerance) {
            continue;
        }
        Lyrics lyrics = fromRecord(record);
        if (!lyrics.synced.isEmpty()) {
            return lyrics;
        }
        if (!plainOnly && !lyrics.isEmpty()) {
            plainOnly = std::move(lyrics);
        }
    }
    return plainOnly.value_or(Lyrics{});
}

QString cleanTitle(const QString &title, const QString &artist)
{
    static const QRegularExpression extras(u"\\s*[(\\[][^)\\]]*\\b(official|audio|video|lyrics?|visuali[sz]er|hq|hd|4k|feat\\.?|ft\\.|with)\\b[^)\\]]*[)\\]]"_s,
                                           QRegularExpression::CaseInsensitiveOption);
    QString clean = title;
    clean.remove(extras);
    // "Daft Punk - Da Funk", as uploads are named.
    const QString prefix = artist + u" - "_s;
    if (!artist.isEmpty() && clean.startsWith(prefix, Qt::CaseInsensitive)) {
        clean = clean.sliced(prefix.size());
    }
    return clean.trimmed();
}

} // namespace DarkMusic::LrcLib
