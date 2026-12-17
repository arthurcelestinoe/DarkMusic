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

    //! The same cover at about `size` pixels, if the service can scale it.
    virtual QUrl coverAtSize(const QUrl &cover, int size) const
    {
        Q_UNUSED(size)
        return cover;
    }
};

} // namespace DarkMusic
