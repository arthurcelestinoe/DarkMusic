// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Catalog.h"
#include "core/Lyrics.h"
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

//! One page of the home page: the first, from /browse with "FEmusic_home", or a
//! later one, from /browse with the previous page's continuation. The charts
//! page ("FEmusic_charts") comes in the same form.
struct HomePage {
    QList<Shelf> shelves; //!< those with something we can show
    //! Token for the next page; empty on the last one.
    QString continuation;
    //! The session the page belongs to: later pages need it.
    QString visitorData;
};
Result<HomePage> parseHomePage(const QByteArray &json);

//! The browse id of the "Lyrics" tab of a /next response; empty when the song
//! has none (the tab is there, but unselectable).
QString parseLyricsBrowseId(const QByteArray &json);

//! The lyrics page (/browse with the id above): plain text, and its source
//! ("Source: LyricFind").
Result<Lyrics> parseLyricsPage(const QByteArray &json);

} // namespace DarkMusic::InnerTube
