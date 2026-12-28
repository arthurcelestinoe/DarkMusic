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

bool SingleInstance::acquire()
{
    // The lock decides, not the socket: two copies started together would both
    // find no server, and the second would take over the first one's name.
    if (!m_lock.tryLock(0)) {
        QLocalSocket socket;
        socket.connectToServer(m_name);
        if (socket.waitForConnected(1000)) {
            socket.write("activate\n");
            socket.waitForBytesWritten(1000);
            socket.disconnectFromServer();
            return false;
        }
        // Locked, and nobody listening: the lock of a copy that was killed.
        // QLockFile tells that by its process id, but in a PID namespace (a
        // container, Flatpak) the id it wrote can be this very process's.
        m_lock.removeStaleLockFile();
        if (!m_lock.tryLock(0)) {
            return false;
        }
    }
    m_server = std::make_unique<QLocalServer>();
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(m_name); // left by a copy that crashed: the lock is ours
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
