// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PlaylistListModel.h"

#include <algorithm>
#include <utility>

using namespace DarkMusic;

int PlaylistListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_playlists.size());
}

QVariant PlaylistListModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Playlist &p = m_playlists.at(index.row());
    switch (role) {
    case PlaylistIdRole:
        return p.id;
    case Qt::DisplayRole:
    case NameRole:
        return p.name;
    case TrackCountRole:
        return p.trackCount;
    case ThumbnailRole:
        return p.thumbnail;
    case OfflineRole:
        return p.offline;
    }
    return {};
}

QHash<int, QByteArray> PlaylistListModel::roleNames() const
{
    return {
        {PlaylistIdRole, "playlistId"},
        {NameRole, "name"},
        {TrackCountRole, "trackCount"},
        {ThumbnailRole, "thumbnail"},
        {OfflineRole, "offline"},
    };
}

void PlaylistListModel::setPlaylists(PlaylistList playlists)
{
    // Same playlists in the same order: keep the view's scroll position.
    if (!playlists.isEmpty() && std::ranges::equal(m_playlists, playlists, {}, &Playlist::id, &Playlist::id)) {
        m_playlists = std::move(playlists);
        Q_EMIT dataChanged(index(0), index(rowCount() - 1));
        return;
    }
    beginResetModel();
    m_playlists = std::move(playlists);
    endResetModel();
    Q_EMIT countChanged();
}
