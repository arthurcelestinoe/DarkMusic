// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SearchParser.h"

#include "Http.h"
#include "JsonPath.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace DarkMusic::InnerTube
{

int parseDuration(QStringView text)
{
    // Up to h:mm:ss, and hours that keep the milliseconds within an int.
    constexpr qint64 MaxSeconds = 500 * 3600;
    qint64 seconds = 0;
    int parts = 0;
    for (const QStringView part : text.trimmed().tokenize(u':')) {
        bool ok = false;
        const qint64 value = part.toLongLong(&ok);
        if (!ok || value < 0 || value > MaxSeconds || ++parts > 3) {
            return -1;
        }
        seconds = seconds * 60 + value;
        if (seconds > MaxSeconds) {
            return -1;
        }
    }
    return parts >= 2 ? int(seconds) : -1;
}

QUrl coverUrl(const QString &url, int size)
{
    // "=w544-h544-l90-rj", or "=s1200" (covers of users' playlists).
    static const QRegularExpression pattern(u"=w\\d+-h\\d+(?=-|$)"_s);
    static const QRegularExpression square(u"=s\\d+(?=-|$)"_s);
    QUrl result(QString(url).replace(pattern, u"=w%1-h%1"_s.arg(size)).replace(square, u"=s%1"_s.arg(size)));
    // The cover is fetched, by QML and for the media notification.
    return isWebUrl(result) ? result : QUrl();
}

namespace
{
//! "Artist • Album • 3:45", with links on the artist and album runs.
void readByline(Track &track, const QJsonArray &runs)
{
    QStringList unlinked;
    for (const QJsonValue &run : runs) {
        const QString text = run[u"text"_s].toString();
        const QString browseId = at(run, u"navigationEndpoint.browseEndpoint.browseId").toString();
        if (browseId.startsWith(u"UC"_s)) {
            track.artists.append(text);
            track.artistIds.append(browseId);
        } else if (browseId.startsWith(u"MPRE"_s)) {
            track.album = text;
            track.albumId = browseId;
        } else if (const int duration = parseDuration(text); duration >= 0) {
            track.durationSeconds = duration;
        } else if (!text.trimmed().isEmpty() && text.trimmed() != u"•"_s && text != u"Song"_s) {
            unlinked.append(text);
        }
    }
    if (track.artists.isEmpty() && !unlinked.isEmpty()) {
        track.artists.append(unlinked.first());
        track.artistIds.append(QString());
    }
}
} // namespace

std::optional<Track> parseListItem(const QJsonObject &item)
{
    Track track;
    track.videoId = at(item, u"playlistItemData.videoId").toString();
    if (track.videoId.isEmpty()) {
        track.videoId =
            at(item, u"overlay.musicItemThumbnailOverlayRenderer.content.musicPlayButtonRenderer.playNavigationEndpoint.watchEndpoint.videoId")
                .toString();
    }
    if (track.videoId.isEmpty()) {
        return std::nullopt; // an artist, album or playlist entry, or unplayable
    }

    const QJsonArray columns = item[u"flexColumns"_s].toArray();
    track.title = runsText(at(columns.at(0), u"musicResponsiveListItemFlexColumnRenderer.text.runs"));

    readByline(track, at(columns.at(1), u"musicResponsiveListItemFlexColumnRenderer.text.runs").toArray());

    // Artist pages put the album in a later column ("plays" sit in between,
    // which must not pass for an artist), album pages the duration in a fixed one.
    for (qsizetype i = 2; i < columns.size(); ++i) {
        for (const QJsonValue &run : at(columns.at(i), u"musicResponsiveListItemFlexColumnRenderer.text.runs").toArray()) {
            const QString browseId = at(run, u"navigationEndpoint.browseEndpoint.browseId").toString();
            if (track.album.isEmpty() && browseId.startsWith(u"MPRE"_s)) {
                track.album = run[u"text"_s].toString();
                track.albumId = browseId;
            }
        }
    }
    for (const QJsonValue &column : item[u"fixedColumns"_s].toArray()) {
        const int duration = parseDuration(runsText(at(column, u"musicResponsiveListItemFixedColumnRenderer.text.runs")));
        if (track.durationSeconds == 0 && duration >= 0) {
            track.durationSeconds = duration;
        }
    }

    track.thumbnail = largestThumbnail(at(item, u"thumbnail.musicThumbnailRenderer.thumbnail.thumbnails"));
    return track;
}

QUrl largestThumbnail(const QJsonValue &thumbnails)
{
    const QJsonArray list = thumbnails.toArray();
    return list.isEmpty() ? QUrl() : coverUrl(list.last()[u"url"_s].toString());
}

Result<TrackList> parseSongSearch(const QByteArray &json)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (!doc.isObject()) {
        return fail(Error::Kind::Parse, u"invalid search response: "_s + error.errorString());
    }

    TrackList tracks;
    for (const QJsonObject &item : findAll(doc[u"contents"_s], u"musicResponsiveListItemRenderer")) {
        if (auto track = parseListItem(item)) {
            tracks.append(std::move(*track));
        }
    }
    return tracks;
}

Result<Track> parseWatchNext(const QByteArray &json, const QString &videoId)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (!doc.isObject()) {
        return fail(Error::Kind::Parse, u"invalid next response: "_s + error.errorString());
    }
    // The queue starts with the song asked for, unless it is unplayable.
    for (const QJsonObject &item : findAll(doc[u"contents"_s], u"playlistPanelVideoRenderer")) {
        if (item[u"videoId"_s].toString() != videoId) {
            continue;
        }
        Track track;
        track.videoId = videoId;
        track.title = runsText(at(item, u"title.runs"));
        readByline(track, at(item, u"longBylineText.runs").toArray());
        if (const int duration = parseDuration(runsText(at(item, u"lengthText.runs"))); duration > 0) {
            track.durationSeconds = duration;
        }
        track.thumbnail = largestThumbnail(at(item, u"thumbnail.thumbnails"));
        return track;
    }
    return fail(Error::Kind::Parse, u"song %1 not in its queue"_s.arg(videoId));
}

} // namespace DarkMusic::InnerTube
