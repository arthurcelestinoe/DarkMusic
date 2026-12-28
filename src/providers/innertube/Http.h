// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QFuture>
#include <QNetworkReply>
#include <QString>
#include <QUrl>

namespace DarkMusic::InnerTube
{

struct HttpResponse {
    int status = 0;
    QByteArray body;
    QNetworkReply::NetworkError error = QNetworkReply::NoError;
    QString errorString;

    bool ok() const
    {
        return error == QNetworkReply::NoError && status >= 200 && status < 300;
    }
};

//! Above this, a reply is cut off and fails: the largest YouTube answers (a
//! playlist page, an artist) are a few MiB.
inline constexpr qint64 MaxResponseBytes = 32 << 20;

//! Wraps a reply in a future that resolves when it finishes. Takes ownership.
QFuture<HttpResponse> collect(QNetworkReply *reply);

//! Whether a URL taken from a response may be fetched or played: https only.
//! A tampered answer could otherwise point the player at file:///…, or send
//! requests in the clear. Plain http only to this device, for the tests' servers.
bool isWebUrl(const QUrl &url);

} // namespace DarkMusic::InnerTube
