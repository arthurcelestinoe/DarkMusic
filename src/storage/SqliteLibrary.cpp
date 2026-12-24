#include "SqliteLibrary.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlQuery>
#include <QTimeZone>
#include <QVariant>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace DarkMusic::Storage
{

namespace
{
const QString TrackColumns = u"t.video_id, t.title, t.artists, t.album, t.duration, t.thumbnail, t.album_id, t.artist_ids"_s;

QStringList stringsFrom(const QVariant &json)
{
    QStringList strings;
    for (const QJsonValue &value : QJsonDocument::fromJson(json.toByteArray()).array()) {
        strings.append(value.toString());
    }
    return strings;
}

QString jsonFrom(const QStringList &strings)
{
    return QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(strings)).toJson(QJsonDocument::Compact));
}

Track trackFrom(const QSqlQuery &query)
{
    Track t;
    t.videoId = query.value(0).toString();
    t.title = query.value(1).toString();
    t.artists = stringsFrom(query.value(2));
    t.album = query.value(3).toString();
    t.durationSeconds = query.value(4).toInt();
    t.thumbnail = QUrl(query.value(5).toString());
    t.albumId = query.value(6).toString();
    t.artistIds = stringsFrom(query.value(7));
    t.artistIds.resize(t.artists.size()); // rows from before the ids were kept
    return t;
}

//! Qt binds a null QString as SQL NULL, which NOT NULL text columns reject.
QString text(const QString &value)
{
    return value.isNull() ? u""_s : value;
}

qint64 now()
{
    return QDateTime::currentMSecsSinceEpoch();
}

QDateTime fromMsecs(const QVariant &value)
{
    return value.isNull() ? QDateTime() : QDateTime::fromMSecsSinceEpoch(value.toLongLong(), QTimeZone::UTC);
}
}

SqliteLibrary::SqliteLibrary(Database *database, QObject *parent)
    : Library(parent)
    , m_database(database)
{
}

bool SqliteLibrary::run(const QString &sql, const QVariantList &bindings)
{
    QSqlQuery query(m_database->connection());
    query.prepare(sql);
    for (const QVariant &value : bindings) {
        query.addBindValue(value);
    }
    return exec(query);
}

bool SqliteLibrary::upsertTrack(const Track &track)
{
    // Metadata from the service changes (thumbnails, titles): newest wins, but
    // a sparser source (no album, no duration) does not erase what we know.
    // An UPDATE, never a REPLACE: replacing deletes the row under its references.
    // The ids go with what they name: the album id with a new album, artist ids
    // kept only while the artists are the same and nothing newer links them.
    const bool linksArtists = std::any_of(track.artistIds.cbegin(), track.artistIds.cend(), [](const QString &id) {
        return !id.isEmpty();
    });
    return run(u"INSERT INTO tracks (video_id, title, artists, album, duration, thumbnail, album_id, artist_ids)"
               " VALUES (?, ?, ?, ?, ?, ?, ?, ?)"
               " ON CONFLICT (video_id) DO UPDATE SET"
               " title = excluded.title, artists = excluded.artists,"
               " album_id = CASE WHEN excluded.album_id <> '' THEN excluded.album_id"
               "   WHEN excluded.album <> '' AND excluded.album <> album THEN '' ELSE album_id END,"
               " album = CASE WHEN excluded.album <> '' THEN excluded.album ELSE album END,"
               " artist_ids = CASE WHEN excluded.artist_ids = '[]' AND excluded.artists = artists THEN artist_ids"
               "   ELSE excluded.artist_ids END,"
               " duration = CASE WHEN excluded.duration > 0 THEN excluded.duration ELSE duration END,"
               " thumbnail = CASE WHEN excluded.thumbnail <> '' THEN excluded.thumbnail ELSE thumbnail END"_s,
               {track.videoId,
                text(track.title),
                jsonFrom(track.artists),
                text(track.album),
                track.durationSeconds,
                text(track.thumbnail.toString()),
                text(track.albumId),
                linksArtists ? jsonFrom(track.artistIds) : u"[]"_s});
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

// --- Favourites

bool SqliteLibrary::isFavorite(const QString &videoId) const
{
    return favoriteAddedAt(videoId).isValid();
}

QDateTime SqliteLibrary::favoriteAddedAt(const QString &videoId) const
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT added_at FROM favorites WHERE video_id = ?"_s);
    query.addBindValue(videoId);
    return exec(query) && query.next() ? fromMsecs(query.value(0)) : QDateTime();
}

void SqliteLibrary::setFavorite(const Track &track, bool favorite, const QDateTime &addedAt)
{
    if (track.videoId.isEmpty() || isFavorite(track.videoId) == favorite) {
        return;
    }
    bool ok = false;
    if (favorite) {
        Transaction transaction(m_database->connection());
        ok = upsertTrack(track)
            && run(u"INSERT INTO favorites (video_id, added_at) VALUES (?, ?)"_s,
                   {track.videoId, addedAt.isValid() ? addedAt.toMSecsSinceEpoch() : now()})
            && transaction.commit();
    } else {
        ok = run(u"DELETE FROM favorites WHERE video_id = ?"_s, {track.videoId});
    }
    if (ok) {
        Q_EMIT favoritesChanged();
    }
}

TrackList SqliteLibrary::favorites() const
{
    return queryTracks(u"SELECT %1 FROM favorites f JOIN tracks t USING (video_id) ORDER BY f.added_at DESC"_s.arg(TrackColumns), {});
}

// --- Playlists

PlaylistList SqliteLibrary::queryPlaylists(const QString &where, const QVariantList &bindings) const
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT p.id, p.name, p.description, p.created_at, p.updated_at,"
                  " COUNT(e.id), COALESCE(SUM(t.duration), 0),"
                  " (SELECT t1.thumbnail FROM playlist_entries e1 JOIN tracks t1 USING (video_id)"
                  "  WHERE e1.playlist_id = p.id ORDER BY e1.position LIMIT 1)"
                  " FROM playlists p"
                  " LEFT JOIN playlist_entries e ON e.playlist_id = p.id"
                  " LEFT JOIN tracks t ON t.video_id = e.video_id"
                  " %1 GROUP BY p.id ORDER BY p.updated_at DESC, p.id DESC"_s.arg(where));
    for (const QVariant &value : bindings) {
        query.addBindValue(value);
    }
    PlaylistList result;
    if (exec(query)) {
        while (query.next()) {
            Playlist p;
            p.id = query.value(0).toLongLong();
            p.name = query.value(1).toString();
            p.description = query.value(2).toString();
            p.createdAt = fromMsecs(query.value(3));
            p.updatedAt = fromMsecs(query.value(4));
            p.trackCount = query.value(5).toInt();
            p.durationSeconds = query.value(6).toInt();
            p.thumbnail = QUrl(query.value(7).toString());
            result.append(p);
        }
    }
    return result;
}

PlaylistList SqliteLibrary::playlists() const
{
    return queryPlaylists({}, {});
}

std::optional<Playlist> SqliteLibrary::playlist(qint64 id) const
{
    const PlaylistList found = queryPlaylists(u"WHERE p.id = ?"_s, {id});
    if (found.isEmpty()) {
        return std::nullopt;
    }
    return found.constFirst();
}

std::optional<qint64> SqliteLibrary::createPlaylist(const QString &name, const QString &description)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        return std::nullopt;
    }
    QSqlQuery query(m_database->connection());
    query.prepare(u"INSERT INTO playlists (name, description, created_at, updated_at) VALUES (?, ?, ?, ?)"_s);
    const qint64 t = now();
    query.addBindValue(trimmed);
    query.addBindValue(text(description));
    query.addBindValue(t);
    query.addBindValue(t);
    if (!exec(query)) {
        return std::nullopt;
    }
    Q_EMIT playlistsChanged();
    return query.lastInsertId().toLongLong();
}

bool SqliteLibrary::touchPlaylist(qint64 id)
{
    return run(u"UPDATE playlists SET updated_at = ? WHERE id = ?"_s, {now(), id});
}

int SqliteLibrary::playlistSize(qint64 id) const
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT COUNT(*) FROM playlist_entries WHERE playlist_id = ?"_s);
    query.addBindValue(id);
    return exec(query) && query.next() ? query.value(0).toInt() : 0;
}

bool SqliteLibrary::updatePlaylist(qint64 id, const QString &name, const QString &description)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    QSqlQuery query(m_database->connection());
    query.prepare(u"UPDATE playlists SET name = ?, description = ?, updated_at = ? WHERE id = ?"_s);
    query.addBindValue(trimmed);
    query.addBindValue(text(description));
    query.addBindValue(now());
    query.addBindValue(id);
    if (!exec(query) || query.numRowsAffected() == 0) {
        return false;
    }
    Q_EMIT playlistsChanged();
    return true;
}

bool SqliteLibrary::deletePlaylist(qint64 id)
{
    // Entries go with it (ON DELETE CASCADE).
    QSqlQuery query(m_database->connection());
    query.prepare(u"DELETE FROM playlists WHERE id = ?"_s);
    query.addBindValue(id);
    if (!exec(query) || query.numRowsAffected() == 0) {
        return false;
    }
    Q_EMIT playlistsChanged();
    return true;
}

TrackList SqliteLibrary::playlistTracks(qint64 id) const
{
    return queryTracks(u"SELECT %1 FROM playlist_entries e JOIN tracks t USING (video_id)"
                       " WHERE e.playlist_id = ? ORDER BY e.position"_s.arg(TrackColumns),
                       {id});
}

bool SqliteLibrary::addToPlaylist(qint64 id, const TrackList &tracks)
{
    if (tracks.isEmpty() || !playlist(id)) {
        return false;
    }
    Transaction transaction(m_database->connection());
    int position = playlistSize(id);
    const qint64 t = now();
    for (const Track &track : tracks) {
        if (track.videoId.isEmpty()) {
            continue;
        }
        if (!upsertTrack(track)
            || !run(u"INSERT INTO playlist_entries (playlist_id, position, video_id, added_at) VALUES (?, ?, ?, ?)"_s,
                    {id, position++, track.videoId, t})) {
            return false;
        }
    }
    if (!touchPlaylist(id) || !transaction.commit()) {
        return false;
    }
    Q_EMIT playlistChanged(id);
    Q_EMIT playlistsChanged();
    return true;
}

bool SqliteLibrary::removeFromPlaylist(qint64 id, int position)
{
    if (position < 0 || position >= playlistSize(id)) {
        return false;
    }
    Transaction transaction(m_database->connection());
    const bool ok = run(u"DELETE FROM playlist_entries WHERE playlist_id = ? AND position = ?"_s, {id, position})
        && run(u"UPDATE playlist_entries SET position = position - 1 WHERE playlist_id = ? AND position > ?"_s, {id, position})
        && touchPlaylist(id) && transaction.commit();
    if (ok) {
        Q_EMIT playlistChanged(id);
        Q_EMIT playlistsChanged();
    }
    return ok;
}

bool SqliteLibrary::movePlaylistTrack(qint64 id, int from, int to)
{
    const int size = playlistSize(id);
    if (from < 0 || from >= size || to < 0 || to >= size) {
        return false;
    }
    if (from == to) {
        return true;
    }
    Transaction transaction(m_database->connection());
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT id FROM playlist_entries WHERE playlist_id = ? AND position = ?"_s);
    query.addBindValue(id);
    query.addBindValue(from);
    if (!exec(query) || !query.next()) {
        return false;
    }
    const qint64 entry = query.value(0).toLongLong();
    query.finish();

    // Close the gap at `from`, open one at `to`.
    const bool shifted = from < to
        ? run(u"UPDATE playlist_entries SET position = position - 1 WHERE playlist_id = ? AND position > ? AND position <= ?"_s, {id, from, to})
        : run(u"UPDATE playlist_entries SET position = position + 1 WHERE playlist_id = ? AND position >= ? AND position < ?"_s, {id, to, from});
    const bool ok = shifted && run(u"UPDATE playlist_entries SET position = ? WHERE id = ?"_s, {to, entry}) && touchPlaylist(id)
        && transaction.commit();
    if (ok) {
        Q_EMIT playlistChanged(id);
        Q_EMIT playlistsChanged();
    }
    return ok;
}

// --- History

void SqliteLibrary::recordPlay(const Track &track)
{
    if (track.videoId.isEmpty()) {
        return;
    }
    Transaction transaction(m_database->connection());
    if (upsertTrack(track) && run(u"INSERT INTO history (video_id, played_at) VALUES (?, ?)"_s, {track.videoId, now()})
        && transaction.commit()) {
        Q_EMIT historyChanged();
    }
}

TrackList SqliteLibrary::recentlyPlayed(int limit) const
{
    return queryTracks(u"SELECT %1 FROM (SELECT video_id, MAX(played_at) AS last FROM history GROUP BY video_id) h"
                       " JOIN tracks t USING (video_id) ORDER BY h.last DESC LIMIT ?"_s.arg(TrackColumns),
                       {limit});
}

TrackList SqliteLibrary::mostPlayed(int limit) const
{
    return queryTracks(u"SELECT %1 FROM (SELECT video_id, COUNT(*) AS plays, MAX(played_at) AS last FROM history GROUP BY video_id) h"
                       " JOIN tracks t USING (video_id) ORDER BY h.plays DESC, h.last DESC LIMIT ?"_s.arg(TrackColumns),
                       {limit});
}

} // namespace DarkMusic::Storage
