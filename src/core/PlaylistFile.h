// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Error.h"
#include "Playlist.h"

#include <QByteArray>
#include <QJsonObject>

#include <optional>

//! A playlist as a file of its own, in JSON: to keep a copy of it, or take it
//! to another device. A file may come from anyone, so reading it checks every
//! value, and drops what it cannot trust.
namespace DarkMusic::PlaylistFile
{

//! Of the format. A newer one is refused: it may mean something else.
constexpr int Version = 1;
//! Larger files are refused before they are read.
constexpr qint64 MaxBytes = 16 * 1024 * 1024;
constexpr int MaxTracks = 10'000;

QByteArray write(const PlaylistData &playlist);

struct Read {
    PlaylistData playlist;
    //! Tracks left out: an id that is not one, say.
    int skipped = 0;
};
//! Fails with Unsupported for a newer version, and Parse for anything else
//! that is not a DarkMusic playlist.
Result<Read> read(const QByteArray &data);

//! An id of the service (video, artist, album, playlist), safe to keep.
bool isId(const QString &id);
//! Text from a file, made one line and cut to `max` characters.
QString cleanText(const QJsonValue &value, int max);
//! A date from a file; invalid if it is not one.
QDateTime dateOf(const QJsonValue &value);

//! A track as the files keep it; shared with the backup of the library.
QJsonObject trackToJson(const Track &track);
//! Nothing if the track has no usable id or no title. Other values it cannot
//! trust are left empty.
std::optional<Track> trackFromJson(const QJsonObject &json);

} // namespace DarkMusic::PlaylistFile
