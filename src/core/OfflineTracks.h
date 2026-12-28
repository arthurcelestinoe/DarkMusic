// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QStringList>

namespace DarkMusic
{

//! The audio of tracks kept on the device, for offline playlists.
class OfflineTracks : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    //! The track's audio is on the device.
    virtual bool isAvailable(const QString &videoId) const = 0;
    //! The tracks to keep, in the order to download them; others are deleted.
    virtual void setWanted(const QStringList &videoIds) = 0;
    //! Downloads wait for room on the device.
    virtual bool isOutOfSpace() const { return false; }
    //! Downloads wait for a network that is not metered (Wi-Fi), as the user asked.
    virtual bool isHeld() const { return false; }

Q_SIGNALS:
    //! A track's audio came or went, or isOutOfSpace() or isHeld() changed.
    void changed();
};

} // namespace DarkMusic
