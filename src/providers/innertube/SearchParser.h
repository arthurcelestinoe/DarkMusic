// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Error.h"
#include "core/Track.h"

#include <QByteArray>
#include <QJsonObject>
#include <QUrl>

#include <optional>

namespace DarkMusic::InnerTube
{

//! Extracts songs from a YouTube Music /search response (WEB_REMIX client).
Result<TrackList> parseSongSearch(const QByteArray &json);

//! A song row (musicResponsiveListItemRenderer) of search results, album and
//! artist pages. Nothing for rows that are not playable songs.
std::optional<Track> parseListItem(const QJsonObject &item);

//! The song `videoId` as listed in a /next response (its "up next" queue),
//! with the links to its artists and album.
Result<Track> parseWatchNext(const QByteArray &json, const QString &videoId);

//! The last (largest) of a `thumbnails` array, through coverUrl().
QUrl largestThumbnail(const QJsonValue &thumbnails);

//! "3:45" or "1:02:03" -> seconds; -1 if it isn't a duration.
int parseDuration(QStringView text);

//! Search results only offer covers up to 120 px. Google's image server takes
//! the size from the URL; the default also suits the larger cards.
QUrl coverUrl(const QString &url, int size = 360);

} // namespace DarkMusic::InnerTube
