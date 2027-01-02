// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>

namespace DarkMusic
{

//! The system's media controls: the notification and lock screen on Android,
//! MPRIS on Linux. Shows what plays and reports what the user asks for there.
//! Each shows what it can of the state, and may never ask for some things.
class MediaControls : public QObject
{
    Q_OBJECT
public:
    enum class Status { Stopped = 0, Loading = 1, Playing = 2, Paused = 3 };

    struct State {
        QString videoId; //!< empty when nothing plays
        QString title;
        QString artist;
        QString album;
        Status status = Status::Stopped;
        qint64 position = 0; //!< ms; assumed to advance by itself while Playing
        qint64 duration = 0;
        bool canGoNext = false;
        bool canGoPrevious = false;
        //! The words, in LRC ("[01:02.34] words") if synced; or empty.
        QString lyrics;
        double volume = 1.0; //!< 0 to 1
        bool shuffled = false;
        bool repeatTrack = false;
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
    void volumeRequested(double volume);
    void shuffleRequested(bool shuffled);
    void repeatTrackRequested(bool repeat);
};

} // namespace DarkMusic
