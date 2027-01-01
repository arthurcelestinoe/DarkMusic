// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QUrl>

namespace DarkMusic
{

//! A user playlist as listed in the library. Its tracks are fetched separately.
struct Playlist {
    qint64 id = 0;
    QString name;
    QString description;
    int trackCount = 0;
    int durationSeconds = 0;
    //! The first track's thumbnail, if any.
    QUrl thumbnail;
    QDateTime createdAt;
    QDateTime updatedAt;
    //! The service's playlist this one was saved from; empty for the user's own.
    QString remoteId;
    //! Its tracks' audio is kept on the device.
    bool offline = false;
    //! The favourites: not renamed nor deleted, each track in it once.
    bool favorites = false;
};

using PlaylistList = QList<Playlist>;

//! What Library::sortPlaylist() orders a playlist's tracks by.
enum class PlaylistOrder {
    Title,
    Duration,
    Added, //!< when each entry was added
};

} // namespace DarkMusic
