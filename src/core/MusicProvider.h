#pragma once

#include "Error.h"
#include "Track.h"

#include <QFuture>

namespace DarkMusic
{

//! Catalogue access: search, browse, playlists. Grows as features land.
class MusicProvider
{
public:
    virtual ~MusicProvider() = default;

    virtual QFuture<Result<TrackList>> searchSongs(const QString &query) = 0;
};

} // namespace DarkMusic
