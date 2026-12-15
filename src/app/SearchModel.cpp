#include "SearchModel.h"

using namespace DarkMusic;
using namespace Qt::StringLiterals;

SearchModel::SearchModel(MusicProvider *provider, QObject *parent)
    : QAbstractListModel(parent)
    , m_provider(provider)
{
}

int SearchModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_tracks.size());
}

QVariant SearchModel::data(const QModelIndex &index, int role) const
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
    }
    return {};
}

QHash<int, QByteArray> SearchModel::roleNames() const
{
    return {
        {VideoIdRole, "videoId"},
        {TitleRole, "title"},
        {ArtistsRole, "artists"},
        {AlbumRole, "album"},
        {DurationRole, "duration"},
        {ThumbnailRole, "thumbnail"},
    };
}

void SearchModel::search(const QString &query)
{
    if (query.trimmed().isEmpty()) {
        return;
    }
    setBusy(true);
    setError({});

    const quint64 request = ++m_request;
    m_provider->searchSongs(query).then(this, [this, request](const Result<TrackList> &result) {
        if (request != m_request) {
            return;
        }
        setBusy(false);
        beginResetModel();
        m_tracks = result.value_or(TrackList{});
        endResetModel();
        if (!result) {
            setError(result.error().message);
        }
    });
}

void SearchModel::setBusy(bool busy)
{
    if (m_busy != busy) {
        m_busy = busy;
        Q_EMIT busyChanged();
    }
}

void SearchModel::setError(const QString &error)
{
    if (m_error != error) {
        m_error = error;
        Q_EMIT errorStringChanged();
    }
}
