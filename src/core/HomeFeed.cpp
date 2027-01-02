// SPDX-FileCopyrightText: 2027 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "HomeFeed.h"

#include "MusicProvider.h"
#include "PlaylistFile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSaveFile>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcHome, "darkmusic.home")

namespace DarkMusic
{

namespace
{
const auto Format = u"darkmusic.home"_s;
constexpr int Version = 1;
constexpr int MaxText = 500;

QString kindName(CatalogItem::Kind kind)
{
    switch (kind) {
    case CatalogItem::Kind::Album:
        return u"album"_s;
    case CatalogItem::Kind::Artist:
        return u"artist"_s;
    case CatalogItem::Kind::Playlist:
        break;
    }
    return u"playlist"_s;
}

std::optional<CatalogItem::Kind> kindNamed(const QString &name)
{
    if (name == u"album"_s) {
        return CatalogItem::Kind::Album;
    }
    if (name == u"artist"_s) {
        return CatalogItem::Kind::Artist;
    }
    if (name == u"playlist"_s) {
        return CatalogItem::Kind::Playlist;
    }
    return std::nullopt;
}
} // namespace

HomeFeed::HomeFeed(MusicProvider *provider, const QString &cacheFile, QObject *parent)
    : QObject(parent)
    , m_provider(provider)
    , m_cacheFile(cacheFile)
{
}

void HomeFeed::load()
{
    if (!m_readCache) {
        m_readCache = true;
        QFile file(m_cacheFile);
        if (file.open(QIODevice::ReadOnly) && file.size() <= MaxCacheBytes) {
            if (auto saved = fromJson(file.readAll())) {
                m_shelves = std::move(saved->shelves);
                m_fetchedAt = saved->fetchedAt;
                Q_EMIT changed();
            }
        }
    }
    const QDateTime now = QDateTime::currentDateTimeUtc();
    // A date ahead of now: the clock was wrong then, or is now.
    const bool fresh = m_fetchedAt.isValid() && m_fetchedAt <= now && m_fetchedAt.secsTo(now) < MaxAgeSeconds;
    if (!m_loading && (m_shelves.isEmpty() || !fresh)) {
        refresh();
    }
}

void HomeFeed::refresh()
{
    if (!m_provider) {
        return;
    }
    m_loading = true;
    const quint64 request = ++m_request;
    Q_EMIT changed();
    m_provider->home().then(this, [this, request](const Result<QList<Shelf>> &home) {
        if (request != m_request) {
            return;
        }
        m_loading = false;
        if (home && !home->isEmpty()) {
            m_shelves = *home;
            m_fetchedAt = QDateTime::currentDateTimeUtc();
            m_error.clear();
            save();
        } else {
            // What was shown stays: better an old home page than none.
            m_error = home ? u"nothing on the home page"_s : home.error().message;
            qCWarning(lcHome) << "cannot fetch the home page:" << m_error;
        }
        Q_EMIT changed();
    });
}

void HomeFeed::save() const
{
    if (m_cacheFile.isEmpty()) {
        return;
    }
    QDir().mkpath(QFileInfo(m_cacheFile).absolutePath());
    QSaveFile file(m_cacheFile);
    const QByteArray json = toJson({m_shelves, m_fetchedAt});
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit()) {
        qCWarning(lcHome) << "cannot save the home page to" << m_cacheFile;
    }
}

QByteArray HomeFeed::toJson(const Saved &saved)
{
    QJsonArray shelves;
    for (const Shelf &shelf : saved.shelves) {
        QJsonArray items;
        for (const CatalogItem &item : shelf.items) {
            items.append(QJsonObject{
                {u"kind"_s, kindName(item.kind)},
                {u"id"_s, item.id},
                {u"title"_s, item.title},
                {u"subtitle"_s, item.subtitle},
                {u"thumbnail"_s, item.thumbnail.toString()},
            });
        }
        QJsonArray tracks;
        for (const Track &track : shelf.tracks) {
            tracks.append(PlaylistFile::trackToJson(track));
        }
        shelves.append(QJsonObject{{u"title"_s, shelf.title}, {u"items"_s, items}, {u"tracks"_s, tracks}});
    }
    return QJsonDocument(QJsonObject{
                             {u"format"_s, Format},
                             {u"version"_s, Version},
                             {u"fetchedAt"_s, saved.fetchedAt.toUTC().toString(Qt::ISODateWithMs)},
                             {u"shelves"_s, shelves},
                         })
        .toJson(QJsonDocument::Compact);
}

std::optional<HomeFeed::Saved> HomeFeed::fromJson(const QByteArray &json)
{
    const QJsonObject doc = QJsonDocument::fromJson(json).object();
    if (doc[u"format"_s].toString() != Format || doc[u"version"_s].toInt() != Version) {
        return std::nullopt; // not ours, or of another version: fetched again
    }
    Saved saved;
    saved.fetchedAt = PlaylistFile::dateOf(doc[u"fetchedAt"_s]);
    for (const QJsonValue &value : doc[u"shelves"_s].toArray()) {
        Shelf shelf;
        shelf.title = PlaylistFile::cleanText(value[u"title"_s], MaxText);
        for (const QJsonValue &entry : value[u"items"_s].toArray()) {
            const auto kind = kindNamed(entry[u"kind"_s].toString());
            const QString id = entry[u"id"_s].toString();
            if (!kind || !PlaylistFile::isId(id)) {
                continue;
            }
            const QUrl thumbnail(entry[u"thumbnail"_s].toString());
            shelf.items.append({
                .kind = *kind,
                .id = id,
                .title = PlaylistFile::cleanText(entry[u"title"_s], MaxText),
                .subtitle = PlaylistFile::cleanText(entry[u"subtitle"_s], MaxText),
                .thumbnail = thumbnail.scheme() == u"https"_s ? thumbnail : QUrl(),
            });
        }
        for (const QJsonValue &entry : value[u"tracks"_s].toArray()) {
            if (auto track = PlaylistFile::trackFromJson(entry.toObject())) {
                shelf.tracks.append(std::move(*track));
            }
        }
        if (!shelf.title.isEmpty() && (!shelf.items.isEmpty() || !shelf.tracks.isEmpty())) {
            saved.shelves.append(std::move(shelf));
        }
    }
    if (saved.shelves.isEmpty() || !saved.fetchedAt.isValid()) {
        return std::nullopt;
    }
    return saved;
}

} // namespace DarkMusic
