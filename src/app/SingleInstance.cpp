// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SingleInstance.h"

#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>

using namespace Qt::StringLiterals;

SingleInstance::SingleInstance(const QString &directory, const QString &name, QObject *parent)
    : QObject(parent)
    , m_lock((QDir().mkpath(directory), QDir(directory).filePath(u"instance.lock"_s)))
    , m_name(name)
{
}

SingleInstance::~SingleInstance() = default;

bool SingleInstance::activateOther()
{
    QLocalSocket socket;
    socket.connectToServer(m_name);
    if (!socket.waitForConnected(1000)) {
        return false;
    }
    socket.write("activate\n");
    socket.waitForBytesWritten(1000);
    socket.disconnectFromServer();
    return true;
}

bool SingleInstance::acquire()
{
    // The lock decides, not the socket: two copies started together would both
    // find no server, and the second would take over the first one's name.
    if (!m_lock.tryLock(0)) {
        // Another copy answers: it shows itself, this one goes.
        if (activateOther()) {
            return false;
        }
        if (m_lock.error() == QLockFile::LockFailedError) {
            // Locked, and nobody listening: the lock of a copy that was killed.
            // QLockFile tells that by its process id, but in a PID namespace (a
            // container, Flatpak) the id it wrote can be this very process's.
            m_lock.removeStaleLockFile();
            if (!m_lock.tryLock(0) && m_lock.error() == QLockFile::LockFailedError) {
                return false; // another copy took it meanwhile
            }
        }
        // No lock to be had (a full disk, no permission): run all the same.
        // Quitting would hide the app, and with it the way to free the space
        // its offline playlists take; the database error, if any, follows.
        if (!m_lock.isLocked()) {
            qWarning("Cannot lock %s: running without a check for other copies", qPrintable(m_lock.fileName()));
        }
    }
    // A copy started while the disk was full runs without the lock: the lock
    // is no proof that none runs, so ask before taking over the server's name.
    if (m_lock.isLocked() && activateOther()) {
        m_lock.unlock();
        return false;
    }
    m_server = std::make_unique<QLocalServer>();
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(m_name); // left by a copy that crashed: nobody answered
    if (m_server->listen(m_name)) {
        connect(m_server.get(), &QLocalServer::newConnection, this, [this] {
            while (QLocalSocket *socket = m_server->nextPendingConnection()) {
                connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
                    if (socket->readAll().startsWith("activate")) {
                        Q_EMIT activationRequested();
                    }
                });
            }
        });
    }
    return true; // without the server, a second copy only fails to show this one
}
