#include "SqliteLibrary.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlQuery>
#include <QVariant>

using namespace Qt::StringLiterals;

namespace DarkMusic::Storage
{

namespace
{
const QString TrackColumns = u"t.video_id, t.title, t.artists, t.album, t.duration, t.thumbnail"_s;

Track trackFrom(const QSqlQuery &query)
{
    Track t;
    t.videoId = query.value(0).toString();
    t.title = query.value(1).toString();
    for (const QJsonValue &artist : QJsonDocument::fromJson(query.value(2).toByteArray()).array()) {
        t.artists.append(artist.toString());
    }
    t.album = query.value(3).toString();
    t.durationSeconds = query.value(4).toInt();
    t.thumbnail = QUrl(query.value(5).toString());
    return t;
}
}

SqliteLibrary::SqliteLibrary(Database *database, QObject *parent)
    : Library(parent)
    , m_database(database)
{
}

void SqliteLibrary::upsertTrack(const Track &track)
{
    // Metadata from the service changes (thumbnails, titles): newest wins.
    QSqlQuery query(m_database->connection());
    query.prepare(u"INSERT OR REPLACE INTO tracks (video_id, title, artists, album, duration, thumbnail) VALUES (?, ?, ?, ?, ?, ?)"_s);
    query.addBindValue(track.videoId);
    query.addBindValue(track.title);
    query.addBindValue(QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(track.artists)).toJson(QJsonDocument::Compact)));
    query.addBindValue(track.album);
    query.addBindValue(track.durationSeconds);
    query.addBindValue(track.thumbnail.toString());
    exec(query);
}

TrackList SqliteLibrary::queryTracks(const QString &sql, const QVariantList &bindings) const
{
    QSqlQuery query(m_database->connection());
    query.prepare(sql);
    for (const QVariant &value : bindings) {
        query.addBindValue(value);
    }
    TrackList tracks;
    if (exec(query)) {
        while (query.next()) {
            tracks.append(trackFrom(query));
        }
    }
    return tracks;
}

bool SqliteLibrary::isFavorite(const QString &videoId) const
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT 1 FROM favorites WHERE video_id = ?"_s);
    query.addBindValue(videoId);
    return exec(query) && query.next();
}

void SqliteLibrary::setFavorite(const Track &track, bool favorite)
{
    if (track.videoId.isEmpty() || isFavorite(track.videoId) == favorite) {
        return;
    }
    QSqlQuery query(m_database->connection());
    if (favorite) {
        upsertTrack(track);
        query.prepare(u"INSERT INTO favorites (video_id, added_at) VALUES (?, ?)"_s);
        query.addBindValue(track.videoId);
        query.addBindValue(QDateTime::currentMSecsSinceEpoch());
    } else {
        query.prepare(u"DELETE FROM favorites WHERE video_id = ?"_s);
        query.addBindValue(track.videoId);
    }
    exec(query);
    Q_EMIT favoritesChanged();
}

TrackList SqliteLibrary::favorites() const
{
    return queryTracks(u"SELECT %1 FROM favorites f JOIN tracks t USING (video_id) ORDER BY f.added_at DESC"_s.arg(TrackColumns), {});
}

void SqliteLibrary::recordPlay(const Track &track)
{
    if (track.videoId.isEmpty()) {
        return;
    }
    upsertTrack(track);
    QSqlQuery query(m_database->connection());
    query.prepare(u"INSERT INTO history (video_id, played_at) VALUES (?, ?)"_s);
    query.addBindValue(track.videoId);
    query.addBindValue(QDateTime::currentMSecsSinceEpoch());
    exec(query);
    Q_EMIT historyChanged();
}

TrackList SqliteLibrary::recentlyPlayed(int limit) const
{
    return queryTracks(u"SELECT %1 FROM (SELECT video_id, MAX(played_at) AS last FROM history GROUP BY video_id) h"
                       " JOIN tracks t USING (video_id) ORDER BY h.last DESC LIMIT ?"_s.arg(TrackColumns),
                       {limit});
}

} // namespace DarkMusic::Storage
