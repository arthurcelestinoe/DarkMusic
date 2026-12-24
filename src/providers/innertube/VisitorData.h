// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Error.h"
#include "core/KeyValueStore.h"

#include <QByteArray>
#include <QFuture>
#include <QObject>

class QNetworkAccessManager;

namespace DarkMusic::InnerTube
{

//! Extracts the visitorData token from https://www.youtube.com/sw.js_data.
Result<QString> parseSwJsData(const QByteArray &body);

//! Fetches the anonymous visitor id once and shares it between requests.
//! Without it, clients such as VISIONOS get "Sign in to confirm you're not a bot".
//! With a KeyValueStore it is kept across runs for 30 days, like YouTube's own cookie.
class VisitorData : public QObject
{
    Q_OBJECT
public:
    explicit VisitorData(QNetworkAccessManager *network, KeyValueStore *store = nullptr, QObject *parent = nullptr);

    //! Resolves to the token, or to an empty string if it cannot be fetched
    //! (callers then go on without it).
    QFuture<QString> get();

    void setNetwork(QNetworkAccessManager *network) { m_network = network; }

    //! Drops the token after the service refused it, unless it has been
    //! replaced already (several requests may notice at once).
    void invalidate(const QString &rejected);

private:
    QNetworkAccessManager *m_network;
    KeyValueStore *m_store;
    QFuture<QString> m_pending;
    QString m_value;
};

} // namespace DarkMusic::InnerTube
