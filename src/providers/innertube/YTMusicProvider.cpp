// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "YTMusicProvider.h"

#include "CatalogParser.h"
#include "Http.h"
#include "SearchParser.h"

#include <QDate>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QPromise>
#include <QUrlQuery>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace DarkMusic::InnerTube
{

namespace
{
// Search params blobs for the filters (ytmusicapi get_search_params,
// Harmony getSearchParams): "EgWKAQ" + filter + "AWoMEA4QChADEAQQCRAF".
constexpr auto SongsFilter = "EgWKAQIIAWoMEA4QChADEAQQCRAF";
constexpr auto AlbumsFilter = "EgWKAQIYAWoMEA4QChADEAQQCRAF";
constexpr auto ArtistsFilter = "EgWKAQIgAWoMEA4QChADEAQQCRAF";
// Playlists come in two filters (ytmusicapi "featured_playlists" and
// "community_playlists"): YouTube Music's own, and users'.
constexpr auto FeaturedPlaylistsFilter = "EgeKAQQoADgBagwQDhAKEAMQBBAJEAU=";
constexpr auto CommunityPlaylistsFilter = "EgeKAQQoAEABagwQDhAKEAMQBBAJEAU=";
constexpr qsizetype FeaturedPlaylistsFirst = 3;
// Enough for any artist's songs (a few hundred); bounds a list that never ends.
constexpr int MaxPlaylistPages = 20;
// The home page comes in a few pages of two or three shelves (about ten in
// all); this bounds one that never ends.
constexpr int MaxHomePages = 6;
constexpr auto UserAgent = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";
}

YTMusicProvider::YTMusicProvider(QNetworkAccessManager *network, QObject *parent)
    : QObject(parent)
    , m_network(network)
{
}

QJsonObject YTMusicProvider::context() const
{
    // WEB_REMIX accepts a version derived from today's date, so it never goes stale.
    const QString version = u"1.%1.01.00"_s.arg(QDate::currentDate().toString(u"yyyyMMdd"_s));
    return QJsonObject{{u"client"_s,
                        QJsonObject{
                            {u"clientName"_s, u"WEB_REMIX"_s},
                            {u"clientVersion"_s, version},
                            {u"hl"_s, u"en"_s},
                            {u"gl"_s, u"US"_s},
                        }}};
}

QNetworkRequest YTMusicProvider::request(QStringView endpoint, const QString &continuation, const QString &visitorData) const
{
    QUrl url(u"https://music.youtube.com/youtubei/v1/"_s + endpoint);
    QUrlQuery query{{u"prettyPrint"_s, u"false"_s}};
    if (!continuation.isEmpty()) {
        // The home page takes its continuations here, not in the body.
        query.addQueryItem(u"ctoken"_s, continuation);
        query.addQueryItem(u"continuation"_s, continuation);
        query.addQueryItem(u"type"_s, u"next"_s);
    }
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setTransferTimeout(15000);
    request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    request.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(UserAgent));
    request.setRawHeader("Origin", "https://music.youtube.com");
    request.setRawHeader("Cookie", "CONSENT=YES+1");
    if (!visitorData.isEmpty()) {
        // Without the session of the first page, the next ones come back empty.
        request.setRawHeader("X-Goog-Visitor-Id", visitorData.toLatin1());
    }
    return request;
}

QFuture<Result<QByteArray>> YTMusicProvider::post(QStringView endpoint, QJsonObject body, const QString &continuation, const QString &visitorData)
{
    body.insert(u"context"_s, context());
    return collect(m_network->post(request(endpoint, continuation, visitorData), QJsonDocument(body).toJson(QJsonDocument::Compact)))
        .then(this, [endpoint = endpoint.toString()](const HttpResponse &response) -> Result<QByteArray> {
            if (!response.ok()) {
                return fail(Error::Kind::Network, u"%1 HTTP %2 %3"_s.arg(endpoint).arg(response.status).arg(response.errorString));
            }
            return response.body;
        });
}

QFuture<Result<TrackList>> YTMusicProvider::searchSongs(const QString &query)
{
    return post(u"search", {{u"query"_s, query}, {u"params"_s, QString::fromLatin1(SongsFilter)}})
        .then(this, [](const Result<QByteArray> &body) -> Result<TrackList> {
            return body.and_then(parseSongSearch);
        });
}

QFuture<Result<CatalogItemList>> YTMusicProvider::searchCatalog(const QString &query, CatalogItem::Kind kind)
{
    if (kind == CatalogItem::Kind::Playlist) {
        return searchPlaylists(query);
    }
    const auto filter = kind == CatalogItem::Kind::Album ? AlbumsFilter : ArtistsFilter;
    return post(u"search", {{u"query"_s, query}, {u"params"_s, QString::fromLatin1(filter)}})
        .then(this, [kind](const Result<QByteArray> &body) -> Result<CatalogItemList> {
            return body.and_then([kind](const QByteArray &json) {
                return parseCatalogSearch(json, kind);
            });
        });
}

QFuture<Result<Track>> YTMusicProvider::track(const QString &videoId)
{
    // What the app does on playing a song; /player knows only the channel.
    return post(u"next", {{u"videoId"_s, videoId}, {u"isAudioOnly"_s, true}})
        .then(this, [videoId](const Result<QByteArray> &body) -> Result<Track> {
            return body.and_then([&videoId](const QByteArray &json) {
                return parseWatchNext(json, videoId);
            });
        });
}

QFuture<Result<Lyrics>> YTMusicProvider::lyrics(const Track &track)
{
    // The song's "Lyrics" tab leads to them.
    return post(u"next", {{u"videoId"_s, track.videoId}, {u"isAudioOnly"_s, true}})
        .then(this,
              [this](const Result<QByteArray> &next) -> QFuture<Result<Lyrics>> {
                  if (!next) {
                      return QtFuture::makeReadyValueFuture(Result<Lyrics>(std::unexpected(next.error())));
                  }
                  const QString browseId = parseLyricsBrowseId(*next);
                  if (browseId.isEmpty()) {
                      return QtFuture::makeReadyValueFuture(Result<Lyrics>(Lyrics{}));
                  }
                  return post(u"browse", {{u"browseId"_s, browseId}}).then(this, [](const Result<QByteArray> &page) -> Result<Lyrics> {
                      return page.and_then(parseLyricsPage);
                  });
              })
        .unwrap();
}

QFuture<Result<Album>> YTMusicProvider::album(const QString &id)
{
    return post(u"browse", {{u"browseId"_s, id}}).then(this, [id](const Result<QByteArray> &body) -> Result<Album> {
        return body.and_then([&id](const QByteArray &json) {
            return parseAlbum(json, id);
        });
    });
}

QFuture<Result<Artist>> YTMusicProvider::artist(const QString &id)
{
    return post(u"browse", {{u"browseId"_s, id}}).then(this, [id](const Result<QByteArray> &body) -> Result<Artist> {
        return body.and_then([&id](const QByteArray &json) {
            return parseArtist(json, id);
        });
    });
}

QFuture<Result<CatalogItemList>> YTMusicProvider::searchPlaylists(const QString &query)
{
    const auto search = [this, &query](const char *filter) {
        return post(u"search", {{u"query"_s, query}, {u"params"_s, QString::fromLatin1(filter)}}).then(this, [](const Result<QByteArray> &body) {
            return body.and_then([](const QByteArray &json) {
                return parseCatalogSearch(json, CatalogItem::Kind::Playlist);
            });
        });
    };
    // Both under way at once; merged when both are done.
    QFuture<Result<CatalogItemList>> community = search(CommunityPlaylistsFilter);
    return search(FeaturedPlaylistsFilter)
        .then(this,
              [this, community](const Result<CatalogItemList> &featured) mutable {
                  return community.then(this, [featured](const Result<CatalogItemList> &community) -> Result<CatalogItemList> {
                      if (!featured && !community) {
                          return community;
                      }
                      // The service's best few first ("Presenting Daft Punk"), then users'.
                      // It sometimes sends a dozen more of its own, mostly loosely related
                      // ("Summer Party"): those go last, not before users' "Best of...".
                      const CatalogItemList own = featured.value_or(CatalogItemList{});
                      const qsizetype top = std::min(own.size(), FeaturedPlaylistsFirst);
                      CatalogItemList items = own.first(top);
                      const auto append = [&items](const CatalogItemList &more) {
                          for (const CatalogItem &item : more) {
                              if (std::none_of(items.cbegin(), items.cend(), [&item](const CatalogItem &other) {
                                      return other.id == item.id;
                                  })) {
                                  items.append(item);
                              }
                          }
                      };
                      append(community.value_or(CatalogItemList{}));
                      append(own.sliced(top));
                      return items;
                  });
              })
        .unwrap();
}

struct YTMusicProvider::PlaylistFetch {
    QPromise<Result<CatalogPlaylist>> promise;
    CatalogPlaylist playlist;
    int pages = 0;
};

QFuture<Result<CatalogPlaylist>> YTMusicProvider::playlist(const QString &id)
{
    auto fetch = std::make_shared<PlaylistFetch>();
    fetch->playlist.id = id;
    fetch->promise.start();
    QFuture<Result<CatalogPlaylist>> future = fetch->promise.future();
    fetchPlaylistPage({{u"browseId"_s, id}}, std::move(fetch));
    return future;
}

void YTMusicProvider::fetchPlaylistPage(QJsonObject body, std::shared_ptr<PlaylistFetch> fetch)
{
    post(u"browse", std::move(body)).then(this, [this, fetch](const Result<QByteArray> &response) {
        const auto page = response.and_then(parsePlaylistPage);
        if (!page) {
            // Half a list would pass for all of it: fail instead.
            fetch->promise.addResult(Result<CatalogPlaylist>(std::unexpected(page.error())));
            fetch->promise.finish();
            return;
        }
        if (fetch->pages == 0) {
            // Every playlist has a title: without one, this is not the page
            // we know how to read.
            if (page->playlist.title.isEmpty()) {
                fetch->promise.addResult(Result<CatalogPlaylist>(fail(Error::Kind::Parse, u"no playlist header in response"_s)));
                fetch->promise.finish();
                return;
            }
            const QString id = fetch->playlist.id;
            fetch->playlist = page->playlist;
            fetch->playlist.id = id;
        }
        fetch->playlist.tracks.append(page->tracks);
        if (!page->continuation.isEmpty()) {
            if (++fetch->pages < MaxPlaylistPages) {
                fetchPlaylistPage({{u"continuation"_s, page->continuation}}, fetch);
                return;
            }
            fetch->playlist.complete = false; // fine to show, not to save
        }
        fetch->promise.addResult(Result<CatalogPlaylist>(std::move(fetch->playlist)));
        fetch->promise.finish();
    });
}

struct YTMusicProvider::HomeFetch {
    QPromise<Result<QList<Shelf>>> promise;
    QList<Shelf> shelves;
    QString continuation;
    QString visitorData;
    int pages = 0;
};

QFuture<Result<QList<Shelf>>> YTMusicProvider::home()
{
    // Both under way at once. The charts first: the home page alone opens with
    // shelves of the season ("Barbecue music"), its charts far below.
    QFuture<Result<QList<Shelf>>> charts = this->charts();
    return homePages()
        .then(this,
              [this, charts](const Result<QList<Shelf>> &home) mutable {
                  return charts.then(this, [home](const Result<QList<Shelf>> &charts) -> Result<QList<Shelf>> {
                      if (!charts || charts->isEmpty()) {
                          return home;
                      }
                      QList<Shelf> shelves = *charts;
                      shelves.append(home.value_or(QList<Shelf>{}));
                      return shelves;
                  });
              })
        .unwrap();
}

QFuture<Result<QList<Shelf>>> YTMusicProvider::charts()
{
    return post(u"browse", {{u"browseId"_s, u"FEmusic_charts"_s}})
        .then(this,
              [this](const Result<QByteArray> &body) -> QFuture<Result<QList<Shelf>>> {
                  const auto page = body.and_then(parseHomePage);
                  if (!page) {
                      return QtFuture::makeReadyValueFuture(Result<QList<Shelf>>(std::unexpected(page.error())));
                  }
                  // "Trending 20 Brazil": the songs of the moment, in the country the
                  // service guesses from the address. Its songs lead the page.
                  QString id;
                  QString title;
                  for (const Shelf &shelf : page->shelves) {
                      for (const CatalogItem &item : shelf.items) {
                          if (id.isEmpty() && item.kind == CatalogItem::Kind::Playlist && item.title.contains(u"Trending"_s, Qt::CaseInsensitive)) {
                              id = item.id;
                              title = item.title;
                          }
                      }
                  }
                  if (id.isEmpty()) {
                      return QtFuture::makeReadyValueFuture(Result<QList<Shelf>>(page->shelves));
                  }
                  return playlist(id).then(this, [shelves = page->shelves, title](const Result<CatalogPlaylist> &trending) mutable -> Result<QList<Shelf>> {
                      if (trending && !trending->tracks.isEmpty()) {
                          shelves.prepend(Shelf{title, {}, trending->tracks});
                      }
                      return shelves;
                  });
              })
        .unwrap();
}

QFuture<Result<QList<Shelf>>> YTMusicProvider::homePages()
{
    auto fetch = std::make_shared<HomeFetch>();
    fetch->promise.start();
    QFuture<Result<QList<Shelf>>> future = fetch->promise.future();
    fetchHomePage(std::move(fetch));
    return future;
}

void YTMusicProvider::fetchHomePage(std::shared_ptr<HomeFetch> fetch)
{
    const bool first = fetch->pages == 0;
    const QJsonObject body = first ? QJsonObject{{u"browseId"_s, u"FEmusic_home"_s}} : QJsonObject{};
    post(u"browse", body, fetch->continuation, fetch->visitorData).then(this, [this, fetch, first](const Result<QByteArray> &response) {
        const auto page = response.and_then(parseHomePage);
        // Unlike a playlist, part of the home page is as good as a shorter one:
        // only the first page must come.
        if (page) {
            fetch->shelves.append(page->shelves);
            if (first) {
                fetch->visitorData = page->visitorData;
            }
            fetch->continuation = page->continuation;
            if (!fetch->continuation.isEmpty() && ++fetch->pages < MaxHomePages) {
                fetchHomePage(fetch);
                return;
            }
        }
        if (first && !page) {
            fetch->promise.addResult(Result<QList<Shelf>>(std::unexpected(page.error())));
        } else if (fetch->shelves.isEmpty()) {
            fetch->promise.addResult(Result<QList<Shelf>>(fail(Error::Kind::Parse, u"no shelf of the home page could be read"_s)));
        } else {
            fetch->promise.addResult(Result<QList<Shelf>>(std::move(fetch->shelves)));
        }
        fetch->promise.finish();
    });
}

QUrl YTMusicProvider::coverAtSize(const QUrl &cover, int size) const
{
    return coverUrl(cover.toString(QUrl::FullyEncoded), size);
}

} // namespace DarkMusic::InnerTube
