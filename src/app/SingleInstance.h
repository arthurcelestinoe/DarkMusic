// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QLockFile>
#include <QObject>
#include <QString>

#include <memory>

class QLocalServer;

//! Keeps a second copy of the app from running on the same data: it would
//! delete the first one's downloads in progress, and write to the same files.
//! The second copy asks the first to show its window, then quits.
class SingleInstance : public QObject
{
    Q_OBJECT
public:
    //! `directory` holds the lock (the app's data directory); `name` tells
    //! copies of the app apart from other programs, and users from each other.
    SingleInstance(const QString &directory, const QString &name, QObject *parent = nullptr);
    ~SingleInstance() override;

    //! True for the first copy, which goes on. Otherwise the first copy was
    //! asked to show itself, and this one should quit.
    bool acquire();

Q_SIGNALS:
    //! Another copy was started: show the window.
    void activationRequested();

private:
    //! Asks a running copy to show itself; false if none answers.
    bool activateOther();

    QLockFile m_lock;
    QString m_name;
    std::unique_ptr<QLocalServer> m_server;
};
