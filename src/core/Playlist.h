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
};

using PlaylistList = QList<Playlist>;

} // namespace DarkMusic
