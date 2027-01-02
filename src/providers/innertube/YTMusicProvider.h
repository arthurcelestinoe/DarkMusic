// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Lyrics.h"
#include "core/MusicProvider.h"

#include <QJsonObject>
#include <QNetworkRequest>
#include <QObject>

#include <memory>

class QNetworkAccessManager;

namespace DarkMusic::InnerTube
{

//! Catalogue access through music.youtube.com/youtubei/v1 with the WEB_REMIX client.
class YTMusicProvider : public QObject, public MusicProvider, public LyricsProvider
{
    Q_OBJECT
public:
    explicit YTMusicProvider(QNetworkAccessManager *network, QObject *parent = nullptr);

    QFuture<Result<TrackList>> searchSongs(const QString &query) override;
    QFuture<Result<CatalogItemList>> searchCatalog(const QString &query, CatalogItem::Kind kind) override;
    QFuture<Result<Album>> album(const QString &id) override;
    QFuture<Result<Artist>> artist(const QString &id) override;
    QFuture<Result<CatalogPlaylist>> playlist(const QString &id) override;
    QFuture<Result<QList<Shelf>>> home() override;
    QFuture<Result<Track>> track(const QString &videoId) override;
    //! Plain lyrics, as the app shows them; never synced.
    QFuture<Result<Lyrics>> lyrics(const Track &track) override;
    QUrl coverAtSize(const QUrl &cover, int size) const override;

private:
    //! `continuation` and `visitorData` for the later pages of the home page.
    QNetworkRequest request(QStringView endpoint, const QString &continuation = {}, const QString &visitorData = {}) const;
    //! POSTs `body` (plus the client context) to an endpoint.
    QFuture<Result<QByteArray>> post(QStringView endpoint, QJsonObject body, const QString &continuation = {}, const QString &visitorData = {});
    QJsonObject context() const;
    QFuture<Result<CatalogItemList>> searchPlaylists(const QString &query);
    struct PlaylistFetch;
    //! Fetches one page of a playlist into `fetch`, then the next, until done.
    void fetchPlaylistPage(QJsonObject body, std::shared_ptr<PlaylistFetch> fetch);
    struct HomeFetch;
    QFuture<Result<QList<Shelf>>> homePages();
    void fetchHomePage(std::shared_ptr<HomeFetch> fetch);
    //! The charts page's shelves, after the songs of its "Trending" chart.
    QFuture<Result<QList<Shelf>>> charts();

    QNetworkAccessManager *m_network;
};

} // namespace DarkMusic::InnerTube
