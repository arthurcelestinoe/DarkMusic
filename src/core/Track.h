// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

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
    //! The service's id for each of `artists`, empty where it links none.
    QStringList artistIds;
    QString album;
    //! The service's id for `album`, empty if unknown.
    QString albumId;
    int durationSeconds = 0;
    QUrl thumbnail;
};

using TrackList = QList<Track>;

} // namespace DarkMusic

Q_DECLARE_METATYPE(DarkMusic::Track)
