// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PlaylistFile.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace DarkMusic::PlaylistFile
{

namespace
{
const auto Format = u"darkmusic.playlist"_s;

// Generous, but a file cannot fill the library with megabytes of text.
constexpr int MaxName = 200;
constexpr int MaxText = 1000;
constexpr int MaxArtists = 50;
constexpr int MaxDuration = 24 * 60 * 60;

QString idOf(const QJsonValue &value)
{
    const QString id = value.toString();
    return isId(id) ? id : QString();
}
}

bool isId(const QString &id)
{
    // Videos, artists (UC...), albums (MPREb_...), playlists (PL..., RDCLAK...).
    static const QRegularExpression pattern(u"\\A[A-Za-z0-9_-]{1,64}\\z"_s);
    return pattern.match(id).hasMatch();
}

QDateTime dateOf(const QJsonValue &value)
{
    const QDateTime date = QDateTime::fromString(value.toString(), Qt::ISODateWithMs);
    return date.isValid() ? date.toUTC() : QDateTime();
}

QString cleanText(const QJsonValue &value, int max)
{
    // One line, without control characters: they could garble where it is shown.
    QString text = value.toString().left(max);
    for (QChar &c : text) {
        if (c.category() == QChar::Other_Control) {
            c = u' ';
        }
    }
    return text.simplified();
}

QJsonObject trackToJson(const Track &track)
{
    QJsonArray artists;
    for (qsizetype i = 0; i < track.artists.size(); ++i) {
        QJsonObject artist{{u"name"_s, track.artists.at(i)}};
        if (const QString id = track.artistIds.value(i); !id.isEmpty()) {
            artist.insert(u"id"_s, id);
        }
        artists.append(artist);
    }
    QJsonObject json{
        {u"videoId"_s, track.videoId},
        {u"title"_s, track.title},
        {u"artists"_s, artists},
        {u"duration"_s, track.durationSeconds},
    };
    if (!track.album.isEmpty() || !track.albumId.isEmpty()) {
        QJsonObject album{{u"name"_s, track.album}};
        if (!track.albumId.isEmpty()) {
            album.insert(u"id"_s, track.albumId);
        }
        json.insert(u"album"_s, album);
    }
    if (!track.thumbnail.isEmpty()) {
        json.insert(u"thumbnail"_s, track.thumbnail.toString());
    }
    return json;
}

std::optional<Track> trackFromJson(const QJsonObject &json)
{
    Track track;
    track.videoId = idOf(json.value(u"videoId"_s));
    if (track.videoId.isEmpty()) {
        return std::nullopt;
    }
    track.title = cleanText(json.value(u"title"_s), MaxText);
    if (track.title.isEmpty()) {
        return std::nullopt;
    }
    const QJsonArray artists = json.value(u"artists"_s).toArray();
    for (const QJsonValue &value : artists) {
        const QString name = cleanText(value[u"name"_s], MaxName);
        if (name.isEmpty()) {
            continue;
        }
        track.artists.append(name);
        track.artistIds.append(idOf(value[u"id"_s]));
        if (track.artists.size() == MaxArtists) {
            break;
        }
    }
    const QJsonObject album = json.value(u"album"_s).toObject();
    track.album = cleanText(album.value(u"name"_s), MaxText);
    track.albumId = idOf(album.value(u"id"_s));
    track.durationSeconds = std::clamp(json.value(u"duration"_s).toInt(), 0, MaxDuration);
    // Shown as an image: only from the web, never a file of this device.
    const QUrl thumbnail(json.value(u"thumbnail"_s).toString(), QUrl::StrictMode);
    if (thumbnail.isValid() && thumbnail.scheme() == u"https"_s && !thumbnail.host().isEmpty()) {
        track.thumbnail = thumbnail;
    }
    return track;
}

QByteArray write(const PlaylistData &playlist)
{
    QJsonArray tracks;
    for (const PlaylistEntry &entry : playlist.entries) {
        QJsonObject track = trackToJson(entry.track);
        if (entry.addedAt.isValid()) {
            track.insert(u"addedAt"_s, entry.addedAt.toUTC().toString(Qt::ISODateWithMs));
        }
        tracks.append(track);
    }
    const QJsonObject json{
        {u"format"_s, Format},
        {u"version"_s, Version},
        {u"name"_s, playlist.name},
        {u"description"_s, playlist.description},
        {u"tracks"_s, tracks},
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
        return fail(Error::Kind::Parse, u"not a DarkMusic playlist"_s);
    }
    const int version = json.value(u"version"_s).toInt(0);
    if (version < 1) {
        return fail(Error::Kind::Parse, u"no version"_s);
    }
    if (version > Version) {
        return fail(Error::Kind::Unsupported, u"version %1, newer than %2"_s.arg(version).arg(Version));
    }

    Read result;
    result.playlist.name = cleanText(json.value(u"name"_s), MaxName);
    result.playlist.description = json.value(u"description"_s).toString().left(MaxText).trimmed();
    const QJsonArray tracks = json.value(u"tracks"_s).toArray();
    for (const QJsonValue &value : tracks) {
        if (result.playlist.entries.size() == MaxTracks) {
            ++result.skipped;
            continue;
        }
        const auto track = trackFromJson(value.toObject());
        if (!track) {
            ++result.skipped;
            continue;
        }
        result.playlist.entries.append({*track, dateOf(value[u"addedAt"_s])});
    }
    return result;
}

} // namespace DarkMusic::PlaylistFile
