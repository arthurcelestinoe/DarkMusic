// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "NetworkMonitor.h"

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcNetwork, "darkmusic.network")

namespace DarkMusic::Platform
{

using Reachability = QNetworkInformation::Reachability;

static constexpr int SettleMs = 500;

NetworkMonitor::NetworkMonitor(QObject *parent)
    : QObject(parent)
{
    m_settle.setSingleShot(true);
    m_settle.setInterval(SettleMs);
    connect(&m_settle, &QTimer::timeout, this, &NetworkMonitor::changed);

    // On Android, Online means that the system has validated the network: until
    // then, DNS and connections fail now and then even though it is connected.
    if (!QNetworkInformation::loadBackendByFeatures(QNetworkInformation::Feature::Reachability)) {
        qCInfo(lcNetwork) << "no network information backend; network changes go unnoticed";
        return;
    }
    QNetworkInformation *info = QNetworkInformation::instance();
    m_reachability = info->reachability();
    m_medium = info->transportMedium();

    connect(info, &QNetworkInformation::reachabilityChanged, this, [this](Reachability reachability) {
        const bool cameOnline = reachability == Reachability::Online && m_reachability != Reachability::Online;
        m_reachability = reachability;
        if (cameOnline) {
            m_settle.start();
        }
    });
    // Android's backend tracks it, but up to Qt 6.11.2 does not say so
    // (QTBUG-148810, fixed by qtbase 35e0ebb5fa): ask it all the same.
    if (info->supports(QNetworkInformation::Feature::Metered) || info->backendName() == QLatin1String("android")) {
        m_metered = info->isMetered();
        connect(info, &QNetworkInformation::isMeteredChanged, this, [this](bool metered) {
            if (metered != m_metered) {
                m_metered = metered;
                Q_EMIT meteredChanged();
            }
        });
    } else {
        qCInfo(lcNetwork) << "the network backend cannot tell metered networks";
    }
    connect(info, &QNetworkInformation::transportMediumChanged, this, [this](QNetworkInformation::TransportMedium medium) {
        const bool switched = medium != m_medium;
        m_medium = medium;
        if (switched && m_reachability == Reachability::Online) {
            m_settle.start();
        }
    });
}

} // namespace DarkMusic::Platform
