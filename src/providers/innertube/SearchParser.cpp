#include "SearchParser.h"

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
    int seconds = 0;
    int parts = 0;
    for (const QStringView part : text.trimmed().tokenize(u':')) {
        bool ok = false;
        const int value = part.toInt(&ok);
        if (!ok || value < 0) {
            return -1;
        }
        seconds = seconds * 60 + value;
        ++parts;
    }
    return parts >= 2 ? seconds : -1;
}

QUrl coverUrl(const QString &url, int size)
{
    static const QRegularExpression pattern(u"=w\\d+-h\\d+(?=-|$)"_s);
    return QUrl(QString(url).replace(pattern, u"=w%1-h%1"_s.arg(size)));
}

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

    // Second column: "Artist • Album • 3:45" with links on artist/album runs.
    QStringList unlinked;
    for (const QJsonValue &run : at(columns.at(1), u"musicResponsiveListItemFlexColumnRenderer.text.runs").toArray()) {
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

} // namespace DarkMusic::InnerTube
