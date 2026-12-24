#pragma once

#include "Track.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace DarkMusic
{

//! An album or artist as listed in search results and on artist pages: enough
//! to show it and to open it.
struct CatalogItem {
    enum class Kind { Album, Artist };

    Kind kind = Kind::Album;
    QString id; //!< the service's id, for MusicProvider::album() or artist()
    QString title;
    QString subtitle; //!< ready to show, e.g. "Album · Daft Punk · 2013"
    QUrl thumbnail;
};

using CatalogItemList = QList<CatalogItem>;

//! A titled group of items on an artist page ("Albums", "Singles & EPs"...).
struct Shelf {
    QString title;
    CatalogItemList items;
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
    //! Where all the artist's songs are, for MusicProvider::playlistTracks().
    //! Empty if the service offers no such list.
    QString songsId;
    QList<Shelf> shelves;
};

} // namespace DarkMusic
