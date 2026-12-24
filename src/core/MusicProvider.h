#pragma once

#include "Catalog.h"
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
    //! Albums or artists matching the query.
    virtual QFuture<Result<CatalogItemList>> searchCatalog(const QString &query, CatalogItem::Kind kind) = 0;
    virtual QFuture<Result<Album>> album(const QString &id) = 0;
    virtual QFuture<Result<Artist>> artist(const QString &id) = 0;
    //! Every track of a list, such as Artist::songsId, however many pages it takes.
    virtual QFuture<Result<TrackList>> playlistTracks(const QString &id) = 0;

    //! The same cover at about `size` pixels, if the service can scale it.
    virtual QUrl coverAtSize(const QUrl &cover, int size) const
    {
        Q_UNUSED(size)
        return cover;
    }
};

} // namespace DarkMusic
