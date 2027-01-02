// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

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
    //! Albums, artists or playlists matching the query.
    virtual QFuture<Result<CatalogItemList>> searchCatalog(const QString &query, CatalogItem::Kind kind) = 0;
    virtual QFuture<Result<Album>> album(const QString &id) = 0;
    virtual QFuture<Result<Artist>> artist(const QString &id) = 0;
    //! A playlist with every track, however many pages it takes. Also what
    //! Artist::songsId names.
    virtual QFuture<Result<CatalogPlaylist>> playlist(const QString &id) = 0;
    //! One song as the service lists it now: for the links to its artists and
    //! album, which songs saved by older versions lack.
    virtual QFuture<Result<Track>> track(const QString &videoId) = 0;
    //! What the service suggests on its home page, shelf by shelf: highlights,
    //! new releases, charts. Never empty when it succeeds.
    virtual QFuture<Result<QList<Shelf>>> home() = 0;

    //! The same cover at about `size` pixels, if the service can scale it.
    virtual QUrl coverAtSize(const QUrl &cover, int size) const
    {
        Q_UNUSED(size)
        return cover;
    }
};

} // namespace DarkMusic
