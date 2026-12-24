// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TrackListModel.h"

using namespace DarkMusic;
using namespace Qt::StringLiterals;

TrackListModel::TrackListModel(Library *library, QObject *parent)
    : QAbstractListModel(parent)
    , m_library(library)
{
    if (m_library) {
        connect(m_library, &Library::favoritesChanged, this, [this] {
            if (!m_tracks.isEmpty()) {
                Q_EMIT dataChanged(index(0), index(rowCount() - 1), {FavoriteRole});
            }
        });
    }
}

int TrackListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_tracks.size());
}

QVariant TrackListModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Track &t = m_tracks.at(index.row());
    switch (role) {
    case VideoIdRole:
        return t.videoId;
    case Qt::DisplayRole:
    case TitleRole:
        return t.title;
    case ArtistsRole:
        return t.artists.join(u", "_s);
    case AlbumRole:
        return t.album;
    case DurationRole:
        return t.durationSeconds;
    case ThumbnailRole:
        return t.thumbnail;
    case FavoriteRole:
        return m_library && m_library->isFavorite(t.videoId);
    }
    return {};
}

QHash<int, QByteArray> TrackListModel::roleNames() const
{
    return {
        {VideoIdRole, "videoId"},
        {TitleRole, "title"},
        {ArtistsRole, "artists"},
        {AlbumRole, "album"},
        {DurationRole, "duration"},
        {ThumbnailRole, "thumbnail"},
        {FavoriteRole, "favorite"},
    };
}

namespace
{
bool sameIds(const TrackList &a, qsizetype aFrom, const TrackList &b, qsizetype bFrom)
{
    if (a.size() - aFrom != b.size() - bFrom) {
        return false;
    }
    for (qsizetype i = 0; aFrom + i < a.size(); ++i) {
        if (a.at(aFrom + i).videoId != b.at(bFrom + i).videoId) {
            return false;
        }
    }
    return true;
}
}

void TrackListModel::setTracks(TrackList tracks)
{
    const qsizetype oldSize = m_tracks.size();
    const qsizetype newSize = tracks.size();
    qsizetype first = 0; // first differing row
    while (first < oldSize && first < newSize && m_tracks.at(first).videoId == tracks.at(first).videoId) {
        ++first;
    }

    if (oldSize == newSize && first == oldSize) {
        // Same tracks: metadata may still have changed.
        m_tracks = std::move(tracks);
        if (newSize > 0) {
            Q_EMIT dataChanged(index(0), index(int(newSize) - 1));
        }
    } else if (newSize == oldSize - 1 && sameIds(m_tracks, first + 1, tracks, first)) {
        beginRemoveRows({}, int(first), int(first));
        m_tracks = std::move(tracks);
        endRemoveRows();
    } else if (newSize == oldSize + 1 && sameIds(m_tracks, first, tracks, first + 1)) {
        beginInsertRows({}, int(first), int(first));
        m_tracks = std::move(tracks);
        endInsertRows();
    } else {
        beginResetModel();
        m_tracks = std::move(tracks);
        endResetModel();
    }
    Q_EMIT countChanged();
}

bool TrackListModel::moveTrack(int from, int to)
{
    const int size = int(m_tracks.size());
    if (from < 0 || from >= size || to < 0 || to >= size || from == to) {
        return false;
    }
    // Qt counts the destination before the move: one past `to` when moving down.
    beginMoveRows({}, from, from, {}, to > from ? to + 1 : to);
    m_tracks.move(from, to);
    endMoveRows();
    return true;
}

int TrackListModel::totalDuration() const
{
    int total = 0;
    for (const Track &t : m_tracks) {
        total += t.durationSeconds;
    }
    return total;
}

const Track *TrackListModel::trackAt(int row) const
{
    return row >= 0 && row < m_tracks.size() ? &m_tracks.at(row) : nullptr;
}
