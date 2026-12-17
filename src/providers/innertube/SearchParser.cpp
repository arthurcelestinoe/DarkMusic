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

// The page layout (tabs, shelves, "top result" cards) changes often; the item
// renderer itself is stable. So collect every list item wherever it appears.
static void collectItems(const QJsonValue &value, QList<QJsonObject> &items)
{
    if (value.isArray()) {
        for (const QJsonValue &child : value.toArray()) {
            collectItems(child, items);
        }
    } else if (value.isObject()) {
        const QJsonObject object = value.toObject();
        for (auto it = object.begin(); it != object.end(); ++it) {
            if (it.key() == u"musicResponsiveListItemRenderer"_s) {
                items.append(it.value().toObject());
            } else {
                collectItems(it.value(), items);
            }
        }
    }
}

static std::optional<Track> parseItem(const QJsonObject &item)
{
    Track track;
    track.videoId = at(item, u"playlistItemData.videoId").toString();
    if (track.videoId.isEmpty()) {
        track.videoId =
            at(item, u"overlay.musicItemThumbnailOverlayRenderer.content.musicPlayButtonRenderer.playNavigationEndpoint.watchEndpoint.videoId")
                .toString();
    }
    if (track.videoId.isEmpty()) {
        return std::nullopt; // an artist, album or playlist entry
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
        } else if (browseId.startsWith(u"MPRE"_s)) {
            track.album = text;
        } else if (const int duration = parseDuration(text); duration >= 0) {
            track.durationSeconds = duration;
        } else if (!text.trimmed().isEmpty() && text.trimmed() != u"•"_s && text != u"Song"_s) {
            unlinked.append(text);
        }
    }
    if (track.artists.isEmpty() && !unlinked.isEmpty()) {
        track.artists.append(unlinked.first());
    }

    const QJsonArray thumbnails = at(item, u"thumbnail.musicThumbnailRenderer.thumbnail.thumbnails").toArray();
    if (!thumbnails.isEmpty()) {
        track.thumbnail = coverUrl(thumbnails.last()[u"url"_s].toString());
    }
    return track;
}

Result<TrackList> parseSongSearch(const QByteArray &json)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (!doc.isObject()) {
        return fail(Error::Kind::Parse, u"invalid search response: "_s + error.errorString());
    }

    QList<QJsonObject> items;
    collectItems(doc[u"contents"_s], items);

    TrackList tracks;
    for (const QJsonObject &item : std::as_const(items)) {
        if (auto track = parseItem(item)) {
            tracks.append(std::move(*track));
        }
    }
    return tracks;
}

} // namespace DarkMusic::InnerTube
