// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>

namespace DarkMusic
{

//! The system's media controls: the notification and lock screen on Android
//! (MPRIS would be another one). Shows what plays and reports what the user
//! asks for there.
class MediaControls : public QObject
{
    Q_OBJECT
public:
    enum class Status { Stopped = 0, Loading = 1, Playing = 2, Paused = 3 };

    struct State {
        QString title;
        QString artist;
        QString album;
        Status status = Status::Stopped;
        qint64 position = 0; //!< ms; assumed to advance by itself while Playing
        qint64 duration = 0;
        bool canGoNext = false;
    };

    using QObject::QObject;

    virtual void update(const State &state) = 0;
    //! An encoded image, or nothing.
    virtual void setCover(const QByteArray &image) = 0;

Q_SIGNALS:
    void playRequested();
    void pauseRequested();
    void nextRequested();
    void previousRequested();
    void seekRequested(qint64 positionMs);
    void stopRequested();
};

} // namespace DarkMusic
