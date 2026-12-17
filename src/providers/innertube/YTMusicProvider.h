#pragma once

#include "core/MusicProvider.h"

#include <QJsonObject>
#include <QNetworkRequest>
#include <QObject>

class QNetworkAccessManager;

namespace DarkMusic::InnerTube
{

//! Catalogue access through music.youtube.com/youtubei/v1 with the WEB_REMIX client.
class YTMusicProvider : public QObject, public MusicProvider
{
    Q_OBJECT
public:
    explicit YTMusicProvider(QNetworkAccessManager *network, QObject *parent = nullptr);

    QFuture<Result<TrackList>> searchSongs(const QString &query) override;
    QUrl coverAtSize(const QUrl &cover, int size) const override;

private:
    QNetworkRequest request(QStringView endpoint) const;
    QJsonObject context() const;

    QNetworkAccessManager *m_network;
};

} // namespace DarkMusic::InnerTube
