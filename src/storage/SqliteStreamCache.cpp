// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SqliteStreamCache.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QTimeZone>
#include <QVariant>

using namespace Qt::StringLiterals;

namespace DarkMusic::Storage
{

QByteArray manifestToJson(const StreamManifest &manifest)
{
    QJsonArray audio;
    for (const AudioStream &s : manifest.audio) {
        audio.append(QJsonObject{
            {u"itag"_s, s.itag},
            {u"mimeType"_s, s.mimeType},
            {u"codec"_s, int(s.codec)},
            {u"bitrate"_s, s.bitrate},
            {u"contentLength"_s, QString::number(s.contentLength)},
            {u"loudnessDb"_s, s.loudnessDb},
            {u"url"_s, s.url.toString(QUrl::FullyEncoded)},
        });
    }
    return QJsonDocument(QJsonObject{
                             {u"videoId"_s, manifest.videoId},
                             {u"source"_s, manifest.source},
                             {u"expiresAt"_s, QString::number(manifest.expiresAt.toSecsSinceEpoch())},
                             {u"audio"_s, audio},
                         })
        .toJson(QJsonDocument::Compact);
}

std::optional<StreamManifest> manifestFromJson(const QByteArray &json)
{
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    if (root.isEmpty()) {
        return std::nullopt;
    }
    StreamManifest m;
    m.videoId = root[u"videoId"_s].toString();
    m.source = root[u"source"_s].toString();
    m.expiresAt = QDateTime::fromSecsSinceEpoch(root[u"expiresAt"_s].toString().toLongLong(), QTimeZone::UTC);
    for (const QJsonValue &v : root[u"audio"_s].toArray()) {
        AudioStream s;
        s.itag = v[u"itag"_s].toInt();
        s.mimeType = v[u"mimeType"_s].toString();
        s.codec = AudioStream::Codec(v[u"codec"_s].toInt());
        s.bitrate = v[u"bitrate"_s].toInt();
        s.contentLength = v[u"contentLength"_s].toString().toLongLong();
        s.loudnessDb = v[u"loudnessDb"_s].toDouble();
        s.url = QUrl(v[u"url"_s].toString());
        m.audio.append(std::move(s));
    }
    if (m.audio.isEmpty()) {
        return std::nullopt;
    }
    return m;
}

SqliteStreamCache::SqliteStreamCache(Database *database)
    : m_database(database)
{
}

std::optional<StreamManifest> SqliteStreamCache::load(const QString &videoId) const
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT manifest FROM stream_cache WHERE video_id = ?"_s);
    query.addBindValue(videoId);
    if (exec(query) && query.next()) {
        return manifestFromJson(query.value(0).toByteArray());
    }
    return std::nullopt;
}

void SqliteStreamCache::store(const StreamManifest &manifest)
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"INSERT OR REPLACE INTO stream_cache (video_id, expires_at, manifest) VALUES (?, ?, ?)"_s);
    query.addBindValue(manifest.videoId);
    query.addBindValue(manifest.expiresAt.toSecsSinceEpoch());
    query.addBindValue(QString::fromUtf8(manifestToJson(manifest)));
    exec(query);
}

void SqliteStreamCache::remove(const QString &videoId)
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"DELETE FROM stream_cache WHERE video_id = ?"_s);
    query.addBindValue(videoId);
    exec(query);
}

void SqliteStreamCache::prune(const QDateTime &now)
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"DELETE FROM stream_cache WHERE expires_at <= ?"_s);
    query.addBindValue(now.toSecsSinceEpoch());
    exec(query);
}

} // namespace DarkMusic::Storage
