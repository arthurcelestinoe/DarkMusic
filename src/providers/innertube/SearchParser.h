#pragma once

#include "core/Error.h"
#include "core/Track.h"

#include <QByteArray>
#include <QUrl>

namespace DarkMusic::InnerTube
{

//! Extracts songs from a YouTube Music /search response (WEB_REMIX client).
Result<TrackList> parseSongSearch(const QByteArray &json);

//! "3:45" or "1:02:03" -> seconds; -1 if it isn't a duration.
int parseDuration(QStringView text);

//! Search results only offer covers up to 120 px. Google's image server takes
//! the size from the URL; the default also suits the larger cards.
QUrl coverUrl(const QString &url, int size = 360);

} // namespace DarkMusic::InnerTube
