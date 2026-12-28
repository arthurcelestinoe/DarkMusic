// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CatalogDetails.h"

#include <QVariantMap>

#include <utility>

using namespace DarkMusic;
using namespace Qt::StringLiterals;

CatalogDetails::CatalogDetails(MusicProvider *provider, QString id, QObject *parent)
    : QObject(parent)
    , m_provider(provider)
    , m_id(std::move(id))
{
}

void CatalogDetails::reload()
{
    if (m_busy) {
        return;
    }
    m_busy = true;
    m_error.clear();
    Q_EMIT changed();
    load();
}

void CatalogDetails::finish(const QString &error)
{
    m_busy = false;
    m_error = error;
    Q_EMIT changed();
}

AlbumDetails::AlbumDetails(MusicProvider *provider, Library *library, const QString &id, QObject *parent)
    : CatalogDetails(provider, id, parent)
    , m_tracks(new TrackListModel(library, this))
{
    reload();
}

QString AlbumDetails::artists() const
{
    return m_album.artists.join(u", "_s);
}

void AlbumDetails::load()
{
    // `this` as context: a page closed meanwhile takes the answer with it.
    m_provider->album(m_id).then(this, [this](const Result<Album> &result) {
        if (result) {
            m_album = *result;
            m_tracks->setTracks(m_album.tracks);
        }
        finish(result ? QString() : result.error().message);
    });
}

ArtistDetails::ArtistDetails(MusicProvider *provider, Library *library, const QString &id, QObject *parent)
    : CatalogDetails(provider, id, parent)
    , m_topSongs(new TrackListModel(library, this))
{
    reload();
}

void ArtistDetails::load()
{
    m_provider->artist(m_id).then(this, [this](const Result<Artist> &result) {
        if (result) {
            m_artist = *result;
            m_topSongs->setTracks(m_artist.topSongs);
            for (const QVariant &shelf : std::as_const(m_shelves)) {
                shelf.toMap().value(u"items"_s).value<QObject *>()->deleteLater();
            }
            m_shelves.clear();
            for (const Shelf &shelf : std::as_const(m_artist.shelves)) {
                auto *items = new CatalogListModel(this);
                items->setItems(shelf.items);
                m_shelves.append(QVariantMap{{u"title"_s, shelf.title}, {u"items"_s, QVariant::fromValue(items)}});
            }
        }
        finish(result ? QString() : result.error().message);
    });
}

CatalogPlaylistDetails::CatalogPlaylistDetails(MusicProvider *provider, Library *library, const QString &id, QObject *parent)
    : CatalogDetails(provider, id, parent)
    , m_library(library)
    , m_tracks(new TrackListModel(library, this))
{
    if (m_library) {
        // The copy may be deleted from the library meanwhile.
        connect(m_library, &Library::playlistsChanged, this, &CatalogPlaylistDetails::savedIdChanged);
    }
    reload();
}

qint64 CatalogPlaylistDetails::savedId() const
{
    return m_library ? m_library->playlistIdForRemote(m_id).value_or(0) : 0;
}

qint64 CatalogPlaylistDetails::saveToLibrary()
{
    if (!m_library || busy() || !errorString().isEmpty() || m_playlist.tracks.isEmpty() || !m_playlist.complete) {
        return 0; // nothing loaded to save, or not all of it
    }
    // Updating replaces the copy's tracks, those the user added among them.
    std::optional<TrackList> before;
    if (const auto copy = m_library->playlistIdForRemote(m_id)) {
        before = m_library->playlistTracks(*copy);
    }
    const qint64 id = m_library->importPlaylist(m_id, m_playlist.title, m_playlist.description, m_playlist.tracks).value_or(0);
    const auto ids = [](const TrackList &tracks) {
        QStringList result;
        for (const Track &track : tracks) {
            result.append(track.videoId);
        }
        return result;
    };
    const bool undoable = id != 0 && before && ids(*before) != ids(m_playlist.tracks);
    m_undo = undoable ? before : std::nullopt;
    Q_EMIT undoableChanged();
    return id;
}

bool CatalogPlaylistDetails::undoUpdate()
{
    if (!m_library || !m_undo) {
        return false;
    }
    const TrackList tracks = *std::exchange(m_undo, std::nullopt);
    Q_EMIT undoableChanged();
    return m_library->importPlaylist(m_id, m_playlist.title, m_playlist.description, tracks).has_value();
}

void CatalogPlaylistDetails::load()
{
    m_provider->playlist(m_id).then(this, [this](const Result<CatalogPlaylist> &result) {
        if (result) {
            m_playlist = *result;
            m_tracks->setTracks(m_playlist.tracks);
        }
        finish(result ? QString() : result.error().message);
    });
}
