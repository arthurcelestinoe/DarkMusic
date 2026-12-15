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

void TrackListModel::setTracks(TrackList tracks)
{
    const bool countChanges = tracks.size() != m_tracks.size();
    beginResetModel();
    m_tracks = std::move(tracks);
    endResetModel();
    if (countChanges) {
        Q_EMIT countChanged();
    }
}

const Track *TrackListModel::trackAt(int row) const
{
    return row >= 0 && row < m_tracks.size() ? &m_tracks.at(row) : nullptr;
}
