// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Http.h"

#include <QHostAddress>
#include <QPromise>

#include <memory>

namespace DarkMusic::InnerTube
{

QFuture<HttpResponse> collect(QNetworkReply *reply)
{
    auto promise = std::make_shared<QPromise<HttpResponse>>();
    promise->start();

    auto tooLarge = std::make_shared<bool>(false);
    QObject::connect(reply, &QNetworkReply::downloadProgress, reply, [reply, tooLarge](qint64 received) {
        if (received > MaxResponseBytes && !*tooLarge) {
            *tooLarge = true;
            reply->abort();
        }
    });
    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, promise, tooLarge] {
        HttpResponse response;
        response.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        response.error = reply->error();
        response.errorString = reply->errorString();
        // All of it may have come at once, before the abort.
        if (*tooLarge || reply->bytesAvailable() > MaxResponseBytes) {
            response.error = QNetworkReply::OperationCanceledError;
            response.errorString = QStringLiteral("response larger than %1 MiB").arg(MaxResponseBytes >> 20);
        } else {
            response.body = reply->readAll();
        }
        reply->deleteLater();

        promise->addResult(std::move(response));
        promise->finish();
    });

    return promise->future();
}

bool isWebUrl(const QUrl &url)
{
    if (!url.isValid() || url.host().isEmpty()) {
        return false;
    }
    const QString scheme = url.scheme();
    return scheme == QLatin1String("https") || (scheme == QLatin1String("http") && QHostAddress(url.host()).isLoopback());
}

} // namespace DarkMusic::InnerTube
