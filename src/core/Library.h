#pragma once

#include "Playlist.h"
#include "Track.h"

#include <QDateTime>
#include <QObject>

#include <optional>

namespace DarkMusic
{

//! The user's own data: favourites, playlists and listening history.
//! Synchronous: implementations are expected to be local and fast.
class Library : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    // --- Favourites: a set of tracks, newest first.
    virtual bool isFavorite(const QString &videoId) const = 0;
    //! `addedAt` restores a previous position (undo); empty means now.
    virtual void setFavorite(const Track &track, bool favorite, const QDateTime &addedAt = {}) = 0;
    //! When the track was favourited; invalid if it is not a favourite.
    virtual QDateTime favoriteAddedAt(const QString &videoId) const = 0;
    virtual TrackList favorites() const = 0;

    // --- Playlists: ordered lists that may repeat a track. Positions are 0-based.
    //! Most recently changed first.
    virtual PlaylistList playlists() const = 0;
    virtual std::optional<Playlist> playlist(qint64 id) const = 0;
    virtual std::optional<qint64> createPlaylist(const QString &name, const QString &description = {}) = 0;
    virtual bool updatePlaylist(qint64 id, const QString &name, const QString &description) = 0;
    virtual bool deletePlaylist(qint64 id) = 0;
    virtual TrackList playlistTracks(qint64 id) const = 0;
    //! Appends to the end.
    virtual bool addToPlaylist(qint64 id, const TrackList &tracks) = 0;
    virtual bool removeFromPlaylist(qint64 id, int position) = 0;
    virtual bool movePlaylistTrack(qint64 id, int from, int to) = 0;

    // --- History.
    virtual void recordPlay(const Track &track) = 0;
    //! Distinct tracks, most recently played first.
    virtual TrackList recentlyPlayed(int limit = 100) const = 0;
    //! Distinct tracks, most plays first; ties go to the most recent.
    virtual TrackList mostPlayed(int limit = 100) const = 0;

Q_SIGNALS:
    void favoritesChanged();
    //! The list of playlists, or a name, count or thumbnail in it, changed.
    void playlistsChanged();
    //! The tracks of one playlist changed.
    void playlistChanged(qint64 id);
    void historyChanged();
};

} // namespace DarkMusic
