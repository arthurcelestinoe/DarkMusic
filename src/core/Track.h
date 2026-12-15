#pragma once

#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace DarkMusic
{

struct Track {
    QString videoId;
    QString title;
    QStringList artists;
    QString album;
    int durationSeconds = 0;
    QUrl thumbnail;
};

using TrackList = QList<Track>;

} // namespace DarkMusic

Q_DECLARE_METATYPE(DarkMusic::Track)
