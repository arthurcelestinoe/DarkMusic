// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CatalogParser.h"

#include "JsonPath.h"
#include "SearchParser.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

#include <optional>

using namespace Qt::StringLiterals;

namespace DarkMusic::InnerTube
{

namespace
{

Result<QJsonObject> parseDocument(const QByteArray &json, const QString &what)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (!doc.isObject()) {
        return fail(Error::Kind::Parse, u"invalid %1 response: %2"_s.arg(what, error.errorString()));
    }
    return doc.object();
}

bool isSeparator(const QString &text)
{
    const QString trimmed = text.trimmed();
    return trimmed.isEmpty() || trimmed == u"•"_s || trimmed == u"&"_s || trimmed == u","_s;
}

std::optional<CatalogItem::Kind> kindOf(const QString &browseId)
{
    if (browseId.startsWith(u"MPRE"_s)) {
        return CatalogItem::Kind::Album;
    }
    if (browseId.startsWith(u"UC"_s)) {
        return CatalogItem::Kind::Artist;
    }
    if (browseId.startsWith(u"VL"_s)) {
        return CatalogItem::Kind::Playlist;
    }
    return std::nullopt;
}

// "Album • Daft Punk • 2013" -> "Album · Daft Punk · 2013". Artists and
// playlists drop the leading "Artist" or "Playlist": where they are listed,
// that goes without saying. Albums keep it: it tells them from singles and EPs.
QString subtitleOf(const QJsonValue &runs, CatalogItem::Kind kind)
{
    QString text;
    const QJsonArray list = runs.toArray();
    for (qsizetype i = 0; i < list.size(); ++i) {
        const QString run = list.at(i)[u"text"_s].toString();
        if (i == 0
            && ((kind == CatalogItem::Kind::Artist && run == u"Artist"_s) || (kind == CatalogItem::Kind::Playlist && run == u"Playlist"_s))) {
            ++i; // and the separator after it
            continue;
        }
        text += run.trimmed() == u"•"_s ? u" · "_s : run;
    }
    return text.trimmed();
}

std::optional<CatalogItem> itemFrom(const QString &browseId, const QJsonValue &title, const QJsonValue &subtitle, const QJsonValue &thumbnails)
{
    const auto kind = kindOf(browseId);
    if (!kind) {
        return std::nullopt;
    }
    CatalogItem item;
    item.kind = *kind;
    item.id = browseId;
    item.title = runsText(title);
    item.subtitle = subtitleOf(subtitle, *kind);
    item.thumbnail = largestThumbnail(thumbnails);
    return item;
}

// A row of search results.
std::optional<CatalogItem> listItem(const QJsonObject &row)
{
    const QJsonArray columns = row[u"flexColumns"_s].toArray();
    return itemFrom(at(row, u"navigationEndpoint.browseEndpoint.browseId").toString(),
                    at(columns.at(0), u"musicResponsiveListItemFlexColumnRenderer.text.runs"),
                    at(columns.at(1), u"musicResponsiveListItemFlexColumnRenderer.text.runs"),
                    at(row, u"thumbnail.musicThumbnailRenderer.thumbnail.thumbnails"));
}

// A card of a carousel.
std::optional<CatalogItem> cardItem(const QJsonObject &card)
{
    return itemFrom(at(card, u"navigationEndpoint.browseEndpoint.browseId").toString(),
                    at(card, u"title.runs"),
                    at(card, u"subtitle.runs"),
                    at(card, u"thumbnailRenderer.musicThumbnailRenderer.thumbnail.thumbnails"));
}

// A card that plays rather than opens: a song or music video.
std::optional<Track> cardTrack(const QJsonObject &card)
{
    Track track;
    track.videoId = at(card, u"navigationEndpoint.watchEndpoint.videoId").toString();
    if (track.videoId.isEmpty()) {
        return std::nullopt;
    }
    track.title = runsText(at(card, u"title.runs"));
    // "Artist • 1.2M views": the linked runs are the artists and the album.
    for (const QJsonValue &run : at(card, u"subtitle.runs").toArray()) {
        const QString browseId = at(run, u"navigationEndpoint.browseEndpoint.browseId").toString();
        if (browseId.startsWith(u"UC"_s)) {
            track.artists.append(run[u"text"_s].toString());
            track.artistIds.append(browseId);
        } else if (browseId.startsWith(u"MPRE"_s)) {
            track.album = run[u"text"_s].toString();
            track.albumId = browseId;
        }
    }
    track.thumbnail = largestThumbnail(at(card, u"thumbnailRenderer.musicThumbnailRenderer.thumbnail.thumbnails"));
    return track;
}

} // namespace

Result<HomePage> parseHomePage(const QByteArray &json)
{
    const auto doc = parseDocument(json, u"home"_s);
    if (!doc) {
        return std::unexpected(doc.error());
    }
    // The first page has its shelves in a section list, later ones in a
    // continuation of it.
    QJsonObject sections = at(*doc, u"continuationContents.sectionListContinuation").toObject();
    if (sections.isEmpty()) {
        sections = findFirst((*doc)[u"contents"_s], u"sectionListRenderer");
    }
    HomePage page;
    page.visitorData = at(*doc, u"responseContext.visitorData").toString();
    page.continuation = at(sections, u"continuations.0.nextContinuationData.continuation").toString();
    for (const QJsonValue &section : sections[u"contents"_s].toArray()) {
        const QJsonObject carousel = section[u"musicCarouselShelfRenderer"_s].toObject();
        if (carousel.isEmpty()) {
            continue; // the "tell us what you like" shelf, and others to act on
        }
        Shelf shelf;
        shelf.title = runsText(at(carousel, u"header.musicCarouselShelfBasicHeaderRenderer.title.runs"));
        for (const QJsonValue &entry : carousel[u"contents"_s].toArray()) {
            if (const QJsonObject card = entry[u"musicTwoRowItemRenderer"_s].toObject(); !card.isEmpty()) {
                if (auto item = cardItem(card)) {
                    shelf.items.append(std::move(*item));
                } else if (auto track = cardTrack(card)) {
                    shelf.tracks.append(std::move(*track));
                }
            } else if (const QJsonObject row = entry[u"musicResponsiveListItemRenderer"_s].toObject(); !row.isEmpty()) {
                // Songs, or on the charts page artists ("Top artists").
                if (auto track = parseListItem(row)) {
                    shelf.tracks.append(std::move(*track));
                } else if (auto item = listItem(row)) {
                    shelf.items.append(std::move(*item));
                }
            }
        }
        if (!shelf.title.isEmpty() && (!shelf.items.isEmpty() || !shelf.tracks.isEmpty())) {
            page.shelves.append(std::move(shelf));
        }
    }
    return page;
}

Result<CatalogItemList> parseCatalogSearch(const QByteArray &json, CatalogItem::Kind kind)
{
    const auto doc = parseDocument(json, u"search"_s);
    if (!doc) {
        return std::unexpected(doc.error());
    }
    CatalogItemList items;
    for (const QJsonObject &row : findAll((*doc)[u"contents"_s], u"musicResponsiveListItemRenderer")) {
        if (auto item = listItem(row); item && item->kind == kind) {
            items.append(std::move(*item));
        }
    }
    return items;
}

Result<Album> parseAlbum(const QByteArray &json, const QString &id)
{
    const auto doc = parseDocument(json, u"album"_s);
    if (!doc) {
        return std::unexpected(doc.error());
    }
    const QJsonObject header = findFirst((*doc)[u"contents"_s], u"musicResponsiveHeaderRenderer");
    if (header.isEmpty()) {
        return fail(Error::Kind::Parse, u"no album header in response"_s);
    }

    Album album;
    album.id = id;
    album.title = runsText(at(header, u"title.runs"));
    // "Album • 2001"
    static const QRegularExpression year(u"^\\d{4}$"_s);
    for (const QJsonValue &run : at(header, u"subtitle.runs").toArray()) {
        const QString text = run[u"text"_s].toString().trimmed();
        if (isSeparator(text)) {
            continue;
        }
        if (year.match(text).hasMatch()) {
            album.year = text;
        } else if (album.type.isEmpty()) {
            album.type = text;
        }
    }
    // "Daft Punk", or "A & B"; "Various Artists" comes without a link.
    QStringList artistIds;
    for (const QJsonValue &run : at(header, u"straplineTextOne.runs").toArray()) {
        const QString text = run[u"text"_s].toString();
        if (isSeparator(text)) {
            continue;
        }
        album.artists.append(text.trimmed());
        const QString browseId = at(run, u"navigationEndpoint.browseEndpoint.browseId").toString();
        artistIds.append(browseId.startsWith(u"UC"_s) ? browseId : QString());
        if (album.artistId.isEmpty() && browseId.startsWith(u"UC"_s)) {
            album.artistId = browseId;
        }
    }
    album.thumbnail = largestThumbnail(at(header, u"thumbnail.musicThumbnailRenderer.thumbnail.thumbnails"));

    // The rows carry neither cover nor, unless it differs, artist.
    for (const QJsonObject &row : findAll((*doc)[u"contents"_s], u"musicResponsiveListItemRenderer")) {
        auto track = parseListItem(row);
        if (!track) {
            continue;
        }
        track->album = album.title;
        track->albumId = album.id;
        if (track->artists.isEmpty()) {
            track->artists = album.artists;
            track->artistIds = artistIds;
        }
        if (track->thumbnail.isEmpty()) {
            track->thumbnail = album.thumbnail;
        }
        album.tracks.append(std::move(*track));
    }
    return album;
}

Result<PlaylistPage> parsePlaylistPage(const QByteArray &json)
{
    const auto doc = parseDocument(json, u"playlist"_s);
    if (!doc) {
        return std::unexpected(doc.error());
    }
    // The first page has the rows under "contents", later ones under
    // "onResponseReceivedActions"; both end with the continuation, if any.
    PlaylistPage page;
    // Only on the first page.
    const QJsonObject header = findFirst(*doc, u"musicResponsiveHeaderRenderer");
    if (!header.isEmpty()) {
        page.playlist.title = runsText(at(header, u"title.runs"));
        page.playlist.author = at(header, u"facepile.avatarStackViewModel.text.content").toString();
        page.playlist.description = runsText(at(header, u"description.musicDescriptionShelfRenderer.description.runs"));
        page.playlist.info = subtitleOf(at(header, u"secondSubtitle.runs"), CatalogItem::Kind::Album);
        page.playlist.thumbnail = largestThumbnail(at(header, u"thumbnail.musicThumbnailRenderer.thumbnail.thumbnails"));
    }
    const QList<QJsonObject> rows = findAll(*doc, u"musicResponsiveListItemRenderer");
    for (const QJsonObject &row : rows) {
        if (auto track = parseListItem(row)) {
            page.tracks.append(std::move(*track));
        }
    }
    // Rows, none of them readable: the service changed its format. As an empty
    // page it would replace a saved copy's tracks with nothing.
    if (!rows.isEmpty() && page.tracks.isEmpty()) {
        return fail(Error::Kind::Parse, u"no track of the playlist could be read"_s);
    }
    const QJsonObject next = findFirst(*doc, u"continuationItemRenderer");
    page.continuation = at(next, u"continuationEndpoint.continuationCommand.token").toString();
    return page;
}

Result<Artist> parseArtist(const QByteArray &json, const QString &id)
{
    const auto doc = parseDocument(json, u"artist"_s);
    if (!doc) {
        return std::unexpected(doc.error());
    }
    // Most artists have the immersive header (a wide banner); some the visual one.
    QJsonObject header = findFirst((*doc)[u"header"_s], u"musicImmersiveHeaderRenderer");
    if (header.isEmpty()) {
        header = findFirst((*doc)[u"header"_s], u"musicVisualHeaderRenderer");
    }
    if (header.isEmpty()) {
        return fail(Error::Kind::Parse, u"no artist header in response"_s);
    }

    Artist artist;
    artist.id = id;
    artist.name = runsText(at(header, u"title.runs"));
    artist.description = runsText(at(header, u"description.runs"));
    // Through coverUrl() the banner comes back as a square crop of its middle.
    artist.thumbnail = largestThumbnail(at(header, u"thumbnail.musicThumbnailRenderer.thumbnail.thumbnails"));
    if (artist.thumbnail.isEmpty()) {
        artist.thumbnail = largestThumbnail(at(header, u"foregroundThumbnail.musicThumbnailRenderer.thumbnail.thumbnails"));
    }

    const QJsonValue contents = (*doc)[u"contents"_s];
    // "Top songs": the first shelf of song rows.
    const QJsonObject songs = findFirst(contents, u"musicShelfRenderer");
    // Its title links to a playlist of all the artist's songs.
    if (const QString all = at(songs, u"title.runs.0.navigationEndpoint.browseEndpoint.browseId").toString(); all.startsWith(u"VL"_s)) {
        artist.songsId = all;
    }
    for (const QJsonValue &entry : songs[u"contents"_s].toArray()) {
        auto track = parseListItem(entry[u"musicResponsiveListItemRenderer"_s].toObject());
        if (!track) {
            continue;
        }
        if (track->artists.isEmpty()) {
            track->artists = {artist.name};
            track->artistIds = {artist.id};
        }
        artist.topSongs.append(std::move(*track));
    }

    for (const QJsonObject &carousel : findAll(contents, u"musicCarouselShelfRenderer")) {
        Shelf shelf;
        shelf.title = runsText(at(carousel, u"header.musicCarouselShelfBasicHeaderRenderer.title.runs"));
        for (const QJsonValue &entry : carousel[u"contents"_s].toArray()) {
            if (auto item = cardItem(entry[u"musicTwoRowItemRenderer"_s].toObject())) {
                shelf.items.append(std::move(*item));
            }
        }
        if (!shelf.items.isEmpty()) {
            artist.shelves.append(std::move(shelf));
        }
    }
    return artist;
}

QString parseLyricsBrowseId(const QByteArray &json)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    for (const QJsonObject &tab : findAll(doc[u"contents"_s], u"tabRenderer")) {
        const QJsonValue browse = at(tab, u"endpoint.browseEndpoint");
        if (at(browse, u"browseEndpointContextSupportedConfigs.browseEndpointContextMusicConfig.pageType").toString()
                == u"MUSIC_PAGE_TYPE_TRACK_LYRICS"_s
            && !tab[u"unselectable"_s].toBool()) {
            return browse[u"browseId"_s].toString();
        }
    }
    return {};
}

Result<Lyrics> parseLyricsPage(const QByteArray &json)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (!doc.isObject()) {
        return fail(Error::Kind::Parse, u"invalid lyrics page: "_s + error.errorString());
    }
    const QJsonObject shelf = findFirst(doc[u"contents"_s], u"musicDescriptionShelfRenderer");
    Lyrics lyrics;
    lyrics.plain = runsText(at(shelf, u"description.runs")).replace(u"\r\n"_s, u"\n"_s);
    if (!lyrics.isEmpty()) {
        lyrics.source = runsText(at(shelf, u"footer.runs"));
    }
    return lyrics;
}

} // namespace DarkMusic::InnerTube
