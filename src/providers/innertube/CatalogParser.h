#pragma once

#include "core/Catalog.h"
#include "core/Error.h"

#include <QByteArray>

namespace DarkMusic::InnerTube
{

//! Albums, artists or playlists from a YouTube Music /search response made with the
//! matching filter. Rows of the other kinds are left out.
Result<CatalogItemList> parseCatalogSearch(const QByteArray &json, CatalogItem::Kind kind);

//! An album page: /browse with an "MPREb_..." id.
Result<Album> parseAlbum(const QByteArray &json, const QString &id);

//! An artist page: /browse with a "UC..." id. Keeps the shelves of albums,
//! artists and playlists; videos are left out.
Result<Artist> parseArtist(const QByteArray &json, const QString &id);

//! One page of a playlist: the first, from /browse with a "VL..." id, or a
//! later one, from /browse with the previous page's continuation.
struct PlaylistPage {
    //! Title, author... from the first page; tracks are in `tracks`.
    CatalogPlaylist playlist;
    TrackList tracks;
    //! Token for the next page; empty on the last one.
    QString continuation;
};
Result<PlaylistPage> parsePlaylistPage(const QByteArray &json);

} // namespace DarkMusic::InnerTube
