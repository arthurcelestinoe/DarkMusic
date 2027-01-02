// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Track.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace DarkMusic
{

//! An album, artist or playlist as listed in search results and on artist
//! pages: enough to show it and to open it.
struct CatalogItem {
    enum class Kind { Album, Artist, Playlist };

    Kind kind = Kind::Album;
    QString id; //!< the service's id, for MusicProvider::album(), artist() or playlist()
    QString title;
    QString subtitle; //!< ready to show, e.g. "Album · Daft Punk · 2013"
    QUrl thumbnail;
};

using CatalogItemList = QList<CatalogItem>;

//! A titled group on an artist page ("Albums", "Singles & EPs"...) or on the
//! home page ("New releases", "Trending songs for you"...): albums, artists
//! and playlists, or songs, or both.
struct Shelf {
    QString title;
    CatalogItemList items;
    TrackList tracks;
};

struct Album {
    QString id;
    QString title;
    QString type; //!< as the service names it: "Album", "Single", "EP"...
    QString year;
    QStringList artists;
    QString artistId; //!< the first artist's, if the service links one
    QUrl thumbnail;
    //! Each carries the album's title, and its cover and artists unless the
    //! service gave the track its own.
    TrackList tracks;
};

struct Artist {
    QString id;
    QString name;
    QString description;
    QUrl thumbnail;
    TrackList topSongs;
    //! Where all the artist's songs are, for MusicProvider::playlist().
    //! Empty if the service offers no such list.
    QString songsId;
    QList<Shelf> shelves;
};

//! A playlist of the service: its editors' or a user's. Not one of the
//! library's (Playlist).
struct CatalogPlaylist {
    QString id;
    QString title;
    QString author; //!< "YouTube Music", or the user who made it
    QString description;
    //! Ready to show, e.g. "25 songs · 1 hour, 49 minutes".
    QString info;
    QUrl thumbnail;
    TrackList tracks;
    //! False when there was more than was fetched: `tracks` is only the start.
    bool complete = true;
};

} // namespace DarkMusic
