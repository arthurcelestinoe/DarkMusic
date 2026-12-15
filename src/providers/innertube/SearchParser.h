#pragma once

#include "core/Error.h"
#include "core/Track.h"

#include <QByteArray>

namespace DarkMusic::InnerTube
{

//! Extracts songs from a YouTube Music /search response (WEB_REMIX client).
Result<TrackList> parseSongSearch(const QByteArray &json);

//! "3:45" or "1:02:03" -> seconds; -1 if it isn't a duration.
int parseDuration(QStringView text);

} // namespace DarkMusic::InnerTube
