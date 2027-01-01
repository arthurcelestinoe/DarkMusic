// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Backup.h"
#include "Error.h"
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

    // --- Favourites: a playlist of its own (favoritesPlaylistId()), which holds
    // each track once and cannot be renamed or deleted. Changes to it announce
    // favoritesChanged() as well as playlistChanged().
    virtual qint64 favoritesPlaylistId() const = 0;
    virtual bool isFavorite(const QString &videoId) const = 0;
    //! A new favourite goes first. `addedAt` and `position` put back one
    //! removed (undo); an empty `addedAt` means now.
    virtual void setFavorite(const Track &track, bool favorite, const QDateTime &addedAt = {}, int position = 0) = 0;
    //! When the track was favourited; invalid if it is not a favourite.
    virtual QDateTime favoriteAddedAt(const QString &videoId) const = 0;
    //! Where it is among the favourites; -1 if it is not one.
    virtual int favoritePosition(const QString &videoId) const = 0;
    virtual TrackList favorites() const = 0;

    //! Brings a saved song's details up to date, such as links to its artists
    //! and album found later. Nothing for songs the library does not have.
    virtual bool updateTrack(const Track &track) = 0;

    // --- Playlists: ordered lists that may repeat a track. Positions are 0-based.
    //! The user's own, most recently changed first: not the favourites, which
    //! playlist() and the rest still take.
    virtual PlaylistList playlists() const = 0;
    virtual std::optional<Playlist> playlist(qint64 id) const = 0;
    virtual std::optional<qint64> createPlaylist(const QString &name, const QString &description = {}) = 0;
    virtual bool updatePlaylist(qint64 id, const QString &name, const QString &description) = 0;
    virtual bool deletePlaylist(qint64 id) = 0;
    virtual TrackList playlistTracks(qint64 id) const = 0;
    //! Its tracks with when each was added, in their order.
    virtual QList<PlaylistEntry> playlistEntries(qint64 id) const = 0;
    //! A new playlist of the user's with those tracks, in one go (an import).
    virtual std::optional<qint64> createPlaylist(const PlaylistData &playlist) = 0;
    //! Appends to the end. Not to the favourites: see setFavorite().
    virtual bool addToPlaylist(qint64 id, const TrackList &tracks) = 0;
    virtual bool removeFromPlaylist(qint64 id, int position) = 0;
    virtual bool movePlaylistTrack(qint64 id, int from, int to) = 0;
    //! Puts the tracks in that order for good. Equal ones keep their order.
    virtual bool sortPlaylist(qint64 id, PlaylistOrder order, Qt::SortOrder direction) = 0;
    //! The entries in their order, as opaque ids: to put it back later with
    //! setPlaylistOrder() (undo).
    virtual QList<qint64> playlistOrder(qint64 id) const = 0;
    //! Fails unless `entries` are the playlist's entries, each once.
    virtual bool setPlaylistOrder(qint64 id, const QList<qint64> &entries) = 0;
    //! Saves a playlist of the service as one of the library's: a copy, which
    //! the user may then change. Saving the same `remoteId` again replaces the
    //! copy's tracks with `tracks` (and keeps its name, which the user may have
    //! changed). Returns the library's id.
    virtual std::optional<qint64> importPlaylist(const QString &remoteId, const QString &name, const QString &description, const TrackList &tracks) = 0;
    //! The library's copy of a playlist of the service, if saved.
    virtual std::optional<qint64> playlistIdForRemote(const QString &remoteId) const = 0;
    //! Keeps the audio of its tracks on the device, those added later included.
    virtual bool setPlaylistOffline(qint64 id, bool offline) = 0;
    //! The tracks of every playlist kept offline, each once. An error is not
    //! an empty list: what is not wanted any more is deleted from the device.
    virtual Result<QStringList> offlineTracks() const = 0;

    // --- History.
    virtual void recordPlay(const Track &track) = 0;
    //! Distinct tracks, most recently played first.
    virtual TrackList recentlyPlayed(int limit = 100) const = 0;
    //! Distinct tracks, most plays first; ties go to the most recent.
    virtual TrackList mostPlayed(int limit = 100) const = 0;
    virtual void clearHistory() = 0;

    // --- Backup: everything above, at once. (Settings are not the library's.)
    virtual LibraryBackup backup() const = 0;
    //! In one go: if it fails, the library is as it was. Announces every change.
    virtual bool restore(const LibraryBackup &backup, RestoreMode mode) = 0;

Q_SIGNALS:
    void favoritesChanged();
    //! The list of playlists, or a name, count or thumbnail in it, changed.
    void playlistsChanged();
    //! The tracks of one playlist changed.
    void playlistChanged(qint64 id);
    void historyChanged();
};

} // namespace DarkMusic
