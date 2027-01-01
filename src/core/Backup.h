// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Playlist.h"

#include <QMap>

namespace DarkMusic
{

//! A play of the history.
struct Play {
    Track track;
    QDateTime playedAt;
};

//! One of the user's playlists, with what the library keeps of it besides its tracks.
struct SavedPlaylist {
    PlaylistData data;
    //! The service's playlist it was saved from, if any.
    QString remoteId;
    bool offline = false;
    QDateTime createdAt;
    QDateTime updatedAt;
};

//! Everything of the user's, without the audio: to restore on another device,
//! or after a reinstall.
struct LibraryBackup {
    QList<PlaylistEntry> favorites;
    bool favoritesOffline = false;
    QList<SavedPlaylist> playlists;
    //! Oldest first.
    QList<Play> history;
    //! The user's settings, by key (see Settings).
    QMap<QString, QString> settings;
};

enum class RestoreMode {
    //! The backup takes the place of the library: what is not in it goes.
    Replace,
    //! What the backup has and the library has not is added; nothing goes.
    Merge,
};

} // namespace DarkMusic
