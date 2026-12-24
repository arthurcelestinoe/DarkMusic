// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Http.h"

#include <QPromise>

#include <memory>

namespace DarkMusic::InnerTube
{

QFuture<HttpResponse> collect(QNetworkReply *reply)
{
    auto promise = std::make_shared<QPromise<HttpResponse>>();
    promise->start();

    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, promise] {
        HttpResponse response;
        response.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        response.body = reply->readAll();
        response.error = reply->error();
        response.errorString = reply->errorString();
        reply->deleteLater();

        promise->addResult(std::move(response));
        promise->finish();
    });

    return promise->future();
}

} // namespace DarkMusic::InnerTube
