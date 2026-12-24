// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QFuture>
#include <QNetworkReply>
#include <QString>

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

//! Wraps a reply in a future that resolves when it finishes. Takes ownership.
QFuture<HttpResponse> collect(QNetworkReply *reply);

} // namespace DarkMusic::InnerTube
