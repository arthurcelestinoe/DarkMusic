// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BackupFile.h"
#include "PlaylistFile.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

using namespace Qt::StringLiterals;

namespace DarkMusic::BackupFile
{

namespace
{
const auto Format = u"darkmusic.backup"_s;

QString dateText(const QDateTime &date)
{
    return date.isValid() ? date.toUTC().toString(Qt::ISODateWithMs) : QString();
}

//! Each track once, for entries to refer to by id: a favourite that is also in
//! three playlists and played a hundred times is written once.
class TrackTable
{
public:
    QString add(const Track &track)
    {
        if (!m_seen.contains(track.videoId)) {
            m_seen.insert(track.videoId);
            m_tracks.append(PlaylistFile::trackToJson(track));
        }
        return track.videoId;
    }
    QJsonArray json() const { return m_tracks; }

private:
    QSet<QString> m_seen;
    QJsonArray m_tracks;
};

QJsonArray entriesJson(const QList<PlaylistEntry> &entries, TrackTable &tracks)
{
    QJsonArray json;
    for (const PlaylistEntry &entry : entries) {
        QJsonObject item{{u"videoId"_s, tracks.add(entry.track)}};
        if (entry.addedAt.isValid()) {
            item.insert(u"addedAt"_s, dateText(entry.addedAt));
        }
        json.append(item);
    }
    return json;
}

QList<PlaylistEntry> entriesOf(const QJsonValue &value, const QHash<QString, Track> &tracks, int &skipped)
{
    QList<PlaylistEntry> entries;
    for (const QJsonValue &item : value.toArray()) {
        const auto track = tracks.constFind(item[u"videoId"_s].toString());
        if (track == tracks.cend() || entries.size() == PlaylistFile::MaxTracks) {
            ++skipped;
            continue;
        }
        entries.append({*track, PlaylistFile::dateOf(item[u"addedAt"_s])});
    }
    return entries;
}
}

QByteArray write(const LibraryBackup &backup, const QString &appVersion)
{
    TrackTable tracks;
    const QJsonObject favorites{
        {u"offline"_s, backup.favoritesOffline},
        {u"entries"_s, entriesJson(backup.favorites, tracks)},
    };
    QJsonArray playlists;
    for (const SavedPlaylist &playlist : backup.playlists) {
        QJsonObject json{
            {u"name"_s, playlist.data.name},
            {u"description"_s, playlist.data.description},
            {u"offline"_s, playlist.offline},
            {u"createdAt"_s, dateText(playlist.createdAt)},
            {u"updatedAt"_s, dateText(playlist.updatedAt)},
            {u"entries"_s, entriesJson(playlist.data.entries, tracks)},
        };
        if (!playlist.remoteId.isEmpty()) {
            json.insert(u"remoteId"_s, playlist.remoteId);
        }
        playlists.append(json);
    }
    QJsonArray history;
    for (const Play &play : backup.history) {
        history.append(QJsonObject{{u"videoId"_s, tracks.add(play.track)}, {u"playedAt"_s, dateText(play.playedAt)}});
    }
    QJsonObject settings;
    for (auto it = backup.settings.cbegin(); it != backup.settings.cend(); ++it) {
        settings.insert(it.key(), it.value());
    }
    const QJsonObject json{
        {u"format"_s, Format},
        {u"version"_s, Version},
        {u"app"_s, appVersion},
        {u"createdAt"_s, dateText(QDateTime::currentDateTimeUtc())},
        {u"tracks"_s, tracks.json()},
        {u"favorites"_s, favorites},
        {u"playlists"_s, playlists},
        {u"history"_s, history},
        {u"settings"_s, settings},
    };
    return QJsonDocument(json).toJson(QJsonDocument::Indented);
}

Result<Read> read(const QByteArray &data)
{
    if (data.size() > MaxBytes) {
        return fail(Error::Kind::Parse, u"the file is too large"_s);
    }
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        return fail(Error::Kind::Parse, u"not JSON: %1"_s.arg(error.errorString()));
    }
    const QJsonObject json = document.object();
    if (json.value(u"format"_s).toString() != Format) {
        return fail(Error::Kind::Parse, u"not a DarkMusic backup"_s);
    }
    const int version = json.value(u"version"_s).toInt(0);
    if (version < 1) {
        return fail(Error::Kind::Parse, u"no version"_s);
    }
    if (version > Version) {
        return fail(Error::Kind::Unsupported, u"version %1, newer than %2"_s.arg(version).arg(Version));
    }

    Read result;
    result.createdAt = PlaylistFile::dateOf(json.value(u"createdAt"_s));
    QHash<QString, Track> tracks;
    for (const QJsonValue &value : json.value(u"tracks"_s).toArray()) {
        if (const auto track = PlaylistFile::trackFromJson(value.toObject())) {
            tracks.insert(track->videoId, *track);
        } else {
            ++result.skipped;
        }
    }

    LibraryBackup &backup = result.backup;
    const QJsonObject favorites = json.value(u"favorites"_s).toObject();
    backup.favoritesOffline = favorites.value(u"offline"_s).toBool();
    // Favourites hold each track once.
    QSet<QString> favorite;
    for (const PlaylistEntry &entry : entriesOf(favorites.value(u"entries"_s), tracks, result.skipped)) {
        if (!favorite.contains(entry.track.videoId)) {
            favorite.insert(entry.track.videoId);
            backup.favorites.append(entry);
        }
    }

    QSet<QString> remoteIds;
    for (const QJsonValue &value : json.value(u"playlists"_s).toArray()) {
        SavedPlaylist playlist;
        playlist.data.name = PlaylistFile::cleanText(value[u"name"_s], 200);
        if (playlist.data.name.isEmpty() || backup.playlists.size() == MaxPlaylists) {
            ++result.skipped;
            continue;
        }
        playlist.data.description = value[u"description"_s].toString().left(1000).trimmed();
        playlist.data.entries = entriesOf(value[u"entries"_s], tracks, result.skipped);
        // Unique in the library: a file that repeats one keeps the first.
        const QString remoteId = value[u"remoteId"_s].toString();
        if (PlaylistFile::isId(remoteId) && !remoteIds.contains(remoteId)) {
            remoteIds.insert(remoteId);
            playlist.remoteId = remoteId;
        }
        playlist.offline = value[u"offline"_s].toBool();
        playlist.createdAt = PlaylistFile::dateOf(value[u"createdAt"_s]);
        playlist.updatedAt = PlaylistFile::dateOf(value[u"updatedAt"_s]);
        backup.playlists.append(playlist);
    }

    const QJsonArray history = json.value(u"history"_s).toArray();
    // The newest, if there are too many: they are what "recently played" shows.
    for (qsizetype i = std::max<qsizetype>(0, history.size() - MaxPlays); i < history.size(); ++i) {
        const QJsonValue value = history.at(i);
        const auto track = tracks.constFind(value[u"videoId"_s].toString());
        const QDateTime playedAt = PlaylistFile::dateOf(value[u"playedAt"_s]);
        if (track == tracks.cend() || !playedAt.isValid()) {
            ++result.skipped;
            continue;
        }
        backup.history.append({*track, playedAt});
    }
    result.skipped += int(std::max<qsizetype>(0, history.size() - MaxPlays));

    // Which keys mean anything is for Settings to say: here only that they are
    // short plain text.
    const QJsonObject settings = json.value(u"settings"_s).toObject();
    for (auto it = settings.constBegin(); it != settings.constEnd() && backup.settings.size() < MaxSettings; ++it) {
        if (it.value().isString() && it.key().size() <= 64) {
            backup.settings.insert(it.key(), it.value().toString().left(256));
        }
    }
    return result;
}

} // namespace DarkMusic::BackupFile
