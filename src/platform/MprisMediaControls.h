// SPDX-FileCopyrightText: 2027 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/MediaControls.h"

#include <QElapsedTimer>
#include <QString>
#include <QVariantMap>

namespace DarkMusic::Platform
{

//! The media controls of Linux desktops: MPRIS on the session bus, which
//! Plasma, GNOME, shell widgets and media keys read and drive.
//! https://specifications.freedesktop.org/mpris-spec/latest/
//! One instance at most: the bus name is the app's.
class MprisMediaControls : public MediaControls
{
    Q_OBJECT
public:
    //! `desktopEntry`: the name of the app's .desktop file, without ".desktop".
    explicit MprisMediaControls(const QString &desktopEntry, QObject *parent = nullptr);
    ~MprisMediaControls() override;

    //! Puts them on the session bus, for the desktop to find. Apart from the
    //! constructor so that tests do not show up in the user's desktop.
    bool offer();

    void update(const State &state) override;
    void setCover(const QByteArray &image) override;

    // For the D-Bus adaptors.
    const State &state() const { return m_state; }
    QString desktopEntry() const { return m_desktopEntry; }
    //! The position now, in microseconds: the controls ask for it, it is not announced.
    qint64 positionUs() const;
    QVariantMap metadata() const;
    QString playbackStatus() const;
    QString trackId() const;

Q_SIGNALS:
    void raiseRequested();
    void quitRequested();
    //! MPRIS Seeked: a jump, which the controls cannot expect.
    void seeked(qint64 positionUs);

private:
    void announce(const QString &interface, const QVariantMap &changed);

    QString m_desktopEntry;
    State m_state;
    QElapsedTimer m_stateAt;
    QString m_coverFile;
    quint64 m_covers = 0;
};

} // namespace DarkMusic::Platform
