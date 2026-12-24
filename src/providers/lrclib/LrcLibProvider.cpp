// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "LrcLibProvider.h"

#include "LrcLibParser.h"

#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPromise>
#include <QUrlQuery>

#include <memory>

using namespace Qt::StringLiterals;

namespace DarkMusic::LrcLib
{

LrcLibProvider::LrcLibProvider(QNetworkAccessManager *network, QObject *parent)
    : QObject(parent)
    , m_network(network)
{
}

QFuture<LrcLibProvider::Reply> LrcLibProvider::get(const QString &path, const QList<std::pair<QString, QString>> &query)
{
    QUrl url(u"https://lrclib.net/api/"_s + path);
    QUrlQuery urlQuery;
    for (const auto &[key, value] : query) {
        urlQuery.addQueryItem(key, QString::fromLatin1(QUrl::toPercentEncoding(value)));
    }
    url.setQuery(urlQuery);
    QNetworkRequest request(url);
    // LRCLIB asks clients to say who they are.
    const QString version = QCoreApplication::applicationVersion();
    request.setHeader(QNetworkRequest::UserAgentHeader, version.isEmpty() ? u"DarkMusic"_s : u"DarkMusic/"_s + version);
    request.setTransferTimeout(10'000);

    QNetworkReply *reply = m_network->get(request);
    auto promise = std::make_shared<QPromise<Reply>>();
    promise->start();
    connect(reply, &QNetworkReply::finished, reply, [reply, promise] {
        Reply result;
        result.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        result.body = reply->readAll();
        // A 404 ("no such song") is an answer, not a failure.
        result.networkError = result.status == 0;
        result.errorString = reply->errorString();
        reply->deleteLater();
        promise->addResult(std::move(result));
        promise->finish();
    });
    return promise->future();
}

QFuture<Result<Lyrics>> LrcLibProvider::lyrics(const Track &track)
{
    const QString artist = track.artists.value(0);
    const int duration = track.durationSeconds;
    QList<std::pair<QString, QString>> query{{u"artist_name"_s, artist}, {u"track_name"_s, track.title}};
    if (duration > 0) {
        query.append({u"duration"_s, QString::number(duration)});
    }
    return get(u"get"_s, query)
        .then(this,
              [this, artist, duration, title = track.title](const Reply &reply) -> QFuture<Result<Lyrics>> {
                  if (reply.networkError) {
                      return QtFuture::makeReadyValueFuture(Result<Lyrics>(fail(Error::Kind::Network, reply.errorString)));
                  }
                  if (reply.status == 200) {
                      const auto found = parseRecord(reply.body);
                      if (!found || !found->isEmpty() || found->instrumental) {
                          return QtFuture::makeReadyValueFuture(found);
                      }
                  }
                  // Not under that exact title (uploads add "(Official Audio)", "[HQ]"...).
                  const QList<std::pair<QString, QString>> search{{u"track_name"_s, cleanTitle(title, artist)}, {u"artist_name"_s, artist}};
                  return get(u"search"_s, search).then(this, [duration](const Reply &reply) -> Result<Lyrics> {
                      if (reply.networkError || reply.status != 200) {
                          return fail(Error::Kind::Network, reply.errorString);
                      }
                      return pickFromSearch(reply.body, duration);
                  });
              })
        .unwrap();
}

} // namespace DarkMusic::LrcLib
