// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Database.h"
#include "core/Library.h"

namespace DarkMusic::Storage
{

class SqliteLibrary : public Library
{
    Q_OBJECT
public:
    //! Plays kept in the history; the oldest go first.
    static constexpr int MaxHistoryPlays = 50'000;

    explicit SqliteLibrary(Database *database, QObject *parent = nullptr);

    qint64 favoritesPlaylistId() const override { return m_favoritesId; }
    bool isFavorite(const QString &videoId) const override;
    void setFavorite(const Track &track, bool favorite, const QDateTime &addedAt = {}, int position = 0) override;
    QDateTime favoriteAddedAt(const QString &videoId) const override;
    int favoritePosition(const QString &videoId) const override;
    TrackList favorites() const override;
    bool updateTrack(const Track &track) override;

    PlaylistList playlists() const override;
    std::optional<Playlist> playlist(qint64 id) const override;
    std::optional<qint64> createPlaylist(const QString &name, const QString &description = {}) override;
    bool updatePlaylist(qint64 id, const QString &name, const QString &description) override;
    bool deletePlaylist(qint64 id) override;
    TrackList playlistTracks(qint64 id) const override;
    QList<PlaylistEntry> playlistEntries(qint64 id) const override;
    std::optional<qint64> createPlaylist(const PlaylistData &playlist) override;
    bool addToPlaylist(qint64 id, const TrackList &tracks) override;
    bool removeFromPlaylist(qint64 id, int position) override;
    bool movePlaylistTrack(qint64 id, int from, int to) override;
    bool sortPlaylist(qint64 id, DarkMusic::PlaylistOrder order, Qt::SortOrder direction) override;
    QList<qint64> playlistOrder(qint64 id) const override;
    bool setPlaylistOrder(qint64 id, const QList<qint64> &entries) override;
    std::optional<qint64> importPlaylist(const QString &remoteId, const QString &name, const QString &description, const TrackList &tracks) override;
    std::optional<qint64> playlistIdForRemote(const QString &remoteId) const override;
    bool setPlaylistOffline(qint64 id, bool offline) override;
    Result<QStringList> offlineTracks() const override;

    void recordPlay(const Track &track) override;
    void clearHistory() override;
    TrackList recentlyPlayed(int limit = 100) const override;
    TrackList mostPlayed(int limit = 100) const override;

    LibraryBackup backup() const override;
    bool restore(const LibraryBackup &backup, RestoreMode mode) override;

private:
    bool upsertTrack(const Track &track);
    bool touchPlaylist(qint64 id);
    int playlistSize(qint64 id) const;
    TrackList queryTracks(const QString &sql, const QVariantList &bindings) const;
    PlaylistList queryPlaylists(const QString &where, const QVariantList &bindings) const;
    //! Runs one statement with positional bindings.
    bool run(const QString &sql, const QVariantList &bindings);
    //! Tells the playlist changed: its tracks, and so the list of playlists.
    void announce(qint64 id);
    //! Without a transaction of their own, for those that hold one.
    bool insertTrackIfNew(const Track &track);
    bool insertEntries(qint64 id, const QList<PlaylistEntry> &entries, int position);
    std::optional<qint64> insertPlaylist(const SavedPlaylist &playlist);

    Database *m_database;
    qint64 m_favoritesId = 0;
};

} // namespace DarkMusic::Storage
