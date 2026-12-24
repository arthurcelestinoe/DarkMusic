// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QNetworkInformation>
#include <QObject>
#include <QTimer>

namespace DarkMusic::Platform
{

//! Tells when the internet connection is usable again, or now goes through
//! another network (Wi-Fi to mobile data and back). Connections opened before
//! may then hang until they time out, so it is the moment to start over.
//!
//! Uses QNetworkInformation; without a backend (e.g. no NetworkManager) it
//! simply never says anything.
class NetworkMonitor : public QObject
{
    Q_OBJECT
public:
    explicit NetworkMonitor(QObject *parent = nullptr);

Q_SIGNALS:
    void changed();

private:
    QNetworkInformation::Reachability m_reachability = QNetworkInformation::Reachability::Unknown;
    QNetworkInformation::TransportMedium m_medium = QNetworkInformation::TransportMedium::Unknown;
    //! One switch brings several updates (Wi-Fi lost, then mobile data online
    //! and its medium): announce them once.
    QTimer m_settle;
};

} // namespace DarkMusic::Platform
