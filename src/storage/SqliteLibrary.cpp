// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SqliteLibrary.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlError>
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
    // Made by the migrations, and never deleted.
    QSqlQuery query(m_database->connection());
    if (query.exec(u"SELECT id FROM playlists WHERE kind = 'favorites'"_s) && query.next()) {
        m_favoritesId = query.value(0).toLongLong();
    } else {
        qCWarning(lcStorage) << "no playlist of favourites";
    }
}

void SqliteLibrary::announce(qint64 id)
{
    Q_EMIT playlistChanged(id);
    if (id == m_favoritesId) {
        Q_EMIT favoritesChanged();
    }
    Q_EMIT playlistsChanged();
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
    return favoritePosition(videoId) >= 0;
}

QDateTime SqliteLibrary::favoriteAddedAt(const QString &videoId) const
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT added_at FROM playlist_entries WHERE playlist_id = ? AND video_id = ?"_s);
    query.addBindValue(m_favoritesId);
    query.addBindValue(videoId);
    return exec(query) && query.next() ? fromMsecs(query.value(0)) : QDateTime();
}

int SqliteLibrary::favoritePosition(const QString &videoId) const
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT position FROM playlist_entries WHERE playlist_id = ? AND video_id = ?"_s);
    query.addBindValue(m_favoritesId);
    query.addBindValue(videoId);
    return exec(query) && query.next() ? query.value(0).toInt() : -1;
}

void SqliteLibrary::setFavorite(const Track &track, bool favorite, const QDateTime &addedAt, int position)
{
    if (track.videoId.isEmpty() || m_favoritesId == 0) {
        return;
    }
    const int current = favoritePosition(track.videoId);
    if ((current >= 0) == favorite) {
        return;
    }
    if (!favorite) {
        removeFromPlaylist(m_favoritesId, current);
        return;
    }
    const int at = std::clamp(position, 0, playlistSize(m_favoritesId));
    Transaction transaction(m_database->connection());
    const bool ok = upsertTrack(track)
        && run(u"UPDATE playlist_entries SET position = position + 1 WHERE playlist_id = ? AND position >= ?"_s, {m_favoritesId, at})
        && run(u"INSERT INTO playlist_entries (playlist_id, position, video_id, added_at) VALUES (?, ?, ?, ?)"_s,
               {m_favoritesId, at, track.videoId, addedAt.isValid() ? addedAt.toMSecsSinceEpoch() : now()})
        && touchPlaylist(m_favoritesId) && transaction.commit();
    if (ok) {
        announce(m_favoritesId);
    }
}

TrackList SqliteLibrary::favorites() const
{
    return playlistTracks(m_favoritesId);
}

bool SqliteLibrary::updateTrack(const Track &track)
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT 1 FROM tracks WHERE video_id = ?"_s);
    query.addBindValue(track.videoId);
    if (!exec(query) || !query.next()) {
        return false;
    }
    query.finish();
    return upsertTrack(track);
}

// --- Playlists

PlaylistList SqliteLibrary::queryPlaylists(const QString &where, const QVariantList &bindings) const
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT p.id, p.name, p.description, p.created_at, p.updated_at, p.remote_id, p.offline, p.kind,"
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
            p.remoteId = query.value(5).toString();
            p.offline = query.value(6).toBool();
            p.favorites = query.value(7).toString() == u"favorites"_s;
            p.trackCount = query.value(8).toInt();
            p.durationSeconds = query.value(9).toInt();
            p.thumbnail = QUrl(query.value(10).toString());
            result.append(p);
        }
    }
    return result;
}

PlaylistList SqliteLibrary::playlists() const
{
    return queryPlaylists(u"WHERE p.kind = ''"_s, {});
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
    query.prepare(u"UPDATE playlists SET name = ?, description = ?, updated_at = ? WHERE id = ? AND kind = ''"_s);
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
    query.prepare(u"DELETE FROM playlists WHERE id = ? AND kind = ''"_s);
    query.addBindValue(id);
    if (!exec(query) || query.numRowsAffected() == 0) {
        return false;
    }
    Q_EMIT playlistsChanged();
    return true;
}

bool SqliteLibrary::setPlaylistOffline(qint64 id, bool offline)
{
    // Not a change to the playlist itself: updated_at, its place in the list, stays.
    QSqlQuery query(m_database->connection());
    query.prepare(u"UPDATE playlists SET offline = ? WHERE id = ?"_s);
    query.addBindValue(offline ? 1 : 0);
    query.addBindValue(id);
    if (!exec(query) || query.numRowsAffected() == 0) {
        return false;
    }
    Q_EMIT playlistsChanged();
    return true;
}

Result<QStringList> SqliteLibrary::offlineTracks() const
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT DISTINCT e.video_id FROM playlist_entries e JOIN playlists p ON p.id = e.playlist_id"
                  " WHERE p.offline = 1 ORDER BY p.updated_at DESC, e.position"_s);
    if (!exec(query)) {
        return fail(Error::Kind::Storage, query.lastError().text());
    }
    QStringList result;
    while (query.next()) {
        result.append(query.value(0).toString());
    }
    // next() also ends on an error (a page of the file unreadable, say).
    if (query.lastError().isValid()) {
        return fail(Error::Kind::Storage, query.lastError().text());
    }
    return result;
}

TrackList SqliteLibrary::playlistTracks(qint64 id) const
{
    return queryTracks(u"SELECT %1 FROM playlist_entries e JOIN tracks t USING (video_id)"
                       " WHERE e.playlist_id = ? ORDER BY e.position"_s.arg(TrackColumns),
                       {id});
}

QList<PlaylistEntry> SqliteLibrary::playlistEntries(qint64 id) const
{
    const TrackList tracks = playlistTracks(id);
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT added_at FROM playlist_entries WHERE playlist_id = ? ORDER BY position"_s);
    query.addBindValue(id);
    QList<PlaylistEntry> entries;
    if (!exec(query)) {
        return entries;
    }
    for (const Track &track : tracks) {
        if (!query.next()) {
            break;
        }
        entries.append({track, fromMsecs(query.value(0))});
    }
    return entries;
}

bool SqliteLibrary::insertTrackIfNew(const Track &track)
{
    // A file says less than the service, and may be old: what the library
    // knows of a track stays.
    return run(u"INSERT INTO tracks (video_id, title, artists, album, duration, thumbnail, album_id, artist_ids)"
               " VALUES (?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT (video_id) DO NOTHING"_s,
               {track.videoId,
                text(track.title),
                jsonFrom(track.artists),
                text(track.album),
                track.durationSeconds,
                text(track.thumbnail.toString()),
                text(track.albumId),
                std::ranges::all_of(track.artistIds, &QString::isEmpty) ? u"[]"_s : jsonFrom(track.artistIds)});
}

bool SqliteLibrary::insertEntries(qint64 id, const QList<PlaylistEntry> &entries, int position)
{
    const qint64 t = now();
    for (const PlaylistEntry &entry : entries) {
        if (entry.track.videoId.isEmpty()) {
            continue;
        }
        const qint64 addedAt = entry.addedAt.isValid() ? entry.addedAt.toMSecsSinceEpoch() : t;
        if (!insertTrackIfNew(entry.track)
            || !run(u"INSERT INTO playlist_entries (playlist_id, position, video_id, added_at) VALUES (?, ?, ?, ?)"_s,
                    {id, position++, entry.track.videoId, addedAt})) {
            return false;
        }
    }
    return true;
}

std::optional<qint64> SqliteLibrary::insertPlaylist(const SavedPlaylist &playlist)
{
    const QString name = playlist.data.name.trimmed();
    if (name.isEmpty()) {
        return std::nullopt;
    }
    const qint64 t = now();
    const auto msecs = [t](const QDateTime &date) {
        return date.isValid() ? date.toMSecsSinceEpoch() : t;
    };
    QSqlQuery query(m_database->connection());
    query.prepare(u"INSERT INTO playlists (name, description, created_at, updated_at, remote_id, offline) VALUES (?, ?, ?, ?, ?, ?)"_s);
    for (const QVariant &value : QVariantList{name,
                                              text(playlist.data.description),
                                              msecs(playlist.createdAt),
                                              msecs(playlist.updatedAt),
                                              playlist.remoteId.isEmpty() ? QVariant() : QVariant(playlist.remoteId),
                                              playlist.offline ? 1 : 0}) {
        query.addBindValue(value);
    }
    if (!exec(query)) {
        return std::nullopt;
    }
    const qint64 id = query.lastInsertId().toLongLong();
    if (!insertEntries(id, playlist.data.entries, 0)) {
        return std::nullopt;
    }
    return id;
}

std::optional<qint64> SqliteLibrary::createPlaylist(const PlaylistData &playlist)
{
    // One transaction: a playlist is either all there or not at all.
    Transaction transaction(m_database->connection());
    SavedPlaylist saved;
    saved.data = playlist;
    const auto id = insertPlaylist(saved);
    if (!id || !transaction.commit()) {
        return std::nullopt;
    }
    announce(*id);
    return id;
}

bool SqliteLibrary::addToPlaylist(qint64 id, const TrackList &tracks)
{
    if (tracks.isEmpty() || id == m_favoritesId || !playlist(id)) {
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
    announce(id);
    return true;
}

std::optional<qint64> SqliteLibrary::playlistIdForRemote(const QString &remoteId) const
{
    if (remoteId.isEmpty()) {
        return std::nullopt;
    }
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT id FROM playlists WHERE remote_id = ?"_s);
    query.addBindValue(remoteId);
    if (exec(query) && query.next()) {
        return query.value(0).toLongLong();
    }
    return std::nullopt;
}

std::optional<qint64> SqliteLibrary::importPlaylist(const QString &remoteId, const QString &name, const QString &description, const TrackList &tracks)
{
    const QString trimmed = name.trimmed();
    if (remoteId.isEmpty() || trimmed.isEmpty()) {
        return std::nullopt;
    }
    // One transaction: a copy is either all there or not at all.
    Transaction transaction(m_database->connection());
    const qint64 t = now();
    std::optional<qint64> id = playlistIdForRemote(remoteId);
    if (id) {
        if (!run(u"DELETE FROM playlist_entries WHERE playlist_id = ?"_s, {*id})) {
            return std::nullopt;
        }
    } else {
        QSqlQuery query(m_database->connection());
        query.prepare(u"INSERT INTO playlists (name, description, created_at, updated_at, remote_id) VALUES (?, ?, ?, ?, ?)"_s);
        for (const QVariant &value : QVariantList{trimmed, text(description), t, t, remoteId}) {
            query.addBindValue(value);
        }
        if (!exec(query)) {
            return std::nullopt;
        }
        id = query.lastInsertId().toLongLong();
    }
    int position = 0;
    for (const Track &track : tracks) {
        if (track.videoId.isEmpty()) {
            continue;
        }
        if (!upsertTrack(track)
            || !run(u"INSERT INTO playlist_entries (playlist_id, position, video_id, added_at) VALUES (?, ?, ?, ?)"_s,
                    {*id, position++, track.videoId, t})) {
            return std::nullopt;
        }
    }
    if (!touchPlaylist(*id) || !transaction.commit()) {
        return std::nullopt;
    }
    announce(*id);
    return id;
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
        announce(id);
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
        announce(id);
    }
    return ok;
}

namespace
{
//! A title as people sort it: "É" as "E", "a" as "A". Not QCollator: without
//! ICU (Android) it puts accented letters after "z".
QString titleKey(const QString &title)
{
    QString key;
    for (const QChar c : title.normalized(QString::NormalizationForm_KD)) {
        if (c.category() != QChar::Mark_NonSpacing) {
            key.append(c);
        }
    }
    return key.toCaseFolded();
}

//! Keys of titleKey() with runs of digits compared by value: "2" before "10".
//! Not QCollator's numeric mode: some of its backends ignore it.
int compareTitles(QStringView a, QStringView b)
{
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i].isDigit() && b[j].isDigit()) {
            const qsizetype startA = i;
            const qsizetype startB = j;
            while (i < a.size() && a[i].isDigit()) {
                ++i;
            }
            while (j < b.size() && b[j].isDigit()) {
                ++j;
            }
            // Leading zeros aside, the longer number is the larger.
            QStringView numberA = a.sliced(startA, i - startA);
            QStringView numberB = b.sliced(startB, j - startB);
            while (numberA.size() > 1 && numberA.front() == u'0') {
                numberA = numberA.sliced(1);
            }
            while (numberB.size() > 1 && numberB.front() == u'0') {
                numberB = numberB.sliced(1);
            }
            if (numberA.size() != numberB.size()) {
                return numberA.size() < numberB.size() ? -1 : 1;
            }
            if (const int c = numberA.compare(numberB); c != 0) {
                return c;
            }
            continue;
        }
        if (a[i] != b[j]) {
            return a[i] < b[j] ? -1 : 1;
        }
        ++i;
        ++j;
    }
    return int(a.size() - i > 0) - int(b.size() - j > 0);
}
}

QList<qint64> SqliteLibrary::playlistOrder(qint64 id) const
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT id FROM playlist_entries WHERE playlist_id = ? ORDER BY position"_s);
    query.addBindValue(id);
    QList<qint64> entries;
    if (exec(query)) {
        while (query.next()) {
            entries.append(query.value(0).toLongLong());
        }
    }
    return entries;
}

bool SqliteLibrary::setPlaylistOrder(qint64 id, const QList<qint64> &entries)
{
    QList<qint64> current = playlistOrder(id);
    QList<qint64> wanted = entries;
    std::ranges::sort(current);
    std::ranges::sort(wanted);
    if (current != wanted || !playlist(id)) {
        return false; // changed meanwhile: an entry added or removed
    }
    Transaction transaction(m_database->connection());
    for (qsizetype i = 0; i < entries.size(); ++i) {
        if (!run(u"UPDATE playlist_entries SET position = ? WHERE id = ?"_s, {int(i), entries.at(i)})) {
            return false;
        }
    }
    if (!touchPlaylist(id) || !transaction.commit()) {
        return false;
    }
    announce(id);
    return true;
}

bool SqliteLibrary::sortPlaylist(qint64 id, PlaylistOrder order, Qt::SortOrder direction)
{
    struct Entry {
        qint64 id;
        QString title;
        int duration;
        qint64 addedAt;
    };
    QList<Entry> entries;
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT e.id, t.title, t.duration, e.added_at FROM playlist_entries e JOIN tracks t USING (video_id)"
                  " WHERE e.playlist_id = ? ORDER BY e.position"_s);
    query.addBindValue(id);
    if (!exec(query)) {
        return false;
    }
    while (query.next()) {
        entries.append({query.value(0).toLongLong(), titleKey(query.value(1).toString()), query.value(2).toInt(), query.value(3).toLongLong()});
    }
    query.finish();

    const auto less = [&](const Entry &a, const Entry &b) {
        switch (order) {
        case PlaylistOrder::Title:
            return compareTitles(a.title, b.title) < 0;
        case PlaylistOrder::Duration:
            return a.duration < b.duration;
        case PlaylistOrder::Added:
            // Added together (a saved playlist): in the order they were added.
            return a.addedAt < b.addedAt || (a.addedAt == b.addedAt && a.id < b.id);
        }
        return false;
    };
    std::ranges::stable_sort(entries, [&](const Entry &a, const Entry &b) {
        return direction == Qt::AscendingOrder ? less(a, b) : less(b, a);
    });
    QList<qint64> ids;
    for (const Entry &entry : std::as_const(entries)) {
        ids.append(entry.id);
    }
    return setPlaylistOrder(id, ids);
}

// --- History

void SqliteLibrary::recordPlay(const Track &track)
{
    if (track.videoId.isEmpty()) {
        return;
    }
    Transaction transaction(m_database->connection());
    // Years of listening, and still a small file. Older plays are let go,
    // which counts them out of "most played" too.
    if (upsertTrack(track) && run(u"INSERT INTO history (video_id, played_at) VALUES (?, ?)"_s, {track.videoId, now()})
        && run(u"DELETE FROM history WHERE id <= (SELECT MAX(id) FROM history) - ?"_s, {MaxHistoryPlays}) && transaction.commit()) {
        Q_EMIT historyChanged();
    }
}

void SqliteLibrary::clearHistory()
{
    if (run(u"DELETE FROM history"_s, {})) {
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

// --- Backup

LibraryBackup SqliteLibrary::backup() const
{
    LibraryBackup backup;
    backup.favorites = playlistEntries(m_favoritesId);
    if (const auto favorites = playlist(m_favoritesId)) {
        backup.favoritesOffline = favorites->offline;
    }
    for (const Playlist &playlist : playlists()) {
        SavedPlaylist saved;
        saved.data = {playlist.name, playlist.description, playlistEntries(playlist.id)};
        saved.remoteId = playlist.remoteId;
        saved.offline = playlist.offline;
        saved.createdAt = playlist.createdAt;
        saved.updatedAt = playlist.updatedAt;
        backup.playlists.append(saved);
    }
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT %1, h.played_at FROM history h JOIN tracks t USING (video_id) ORDER BY h.id"_s.arg(TrackColumns));
    if (exec(query)) {
        while (query.next()) {
            backup.history.append({trackFrom(query), fromMsecs(query.value(8))});
        }
    }
    return backup;
}

bool SqliteLibrary::restore(const LibraryBackup &backup, RestoreMode mode)
{
    if (m_favoritesId == 0) {
        return false;
    }
    Transaction transaction(m_database->connection());
    const bool replace = mode == RestoreMode::Replace;
    if (replace) {
        // The tracks stay: they cost little, and history or playlists of the
        // backup may bring them back. Entries go with their playlists.
        if (!run(u"DELETE FROM playlists WHERE kind = ''"_s, {})
            || !run(u"DELETE FROM playlist_entries WHERE playlist_id = ?"_s, {m_favoritesId})
            || !run(u"DELETE FROM history"_s, {})
            || !run(u"UPDATE playlists SET offline = ? WHERE id = ?"_s, {backup.favoritesOffline ? 1 : 0, m_favoritesId})) {
            return false;
        }
    }

    // Favourites: in merge, those not there yet go after the others.
    QList<PlaylistEntry> favorites;
    for (const PlaylistEntry &entry : backup.favorites) {
        if (replace || !isFavorite(entry.track.videoId)) {
            favorites.append(entry);
        }
    }
    if (!insertEntries(m_favoritesId, favorites, playlistSize(m_favoritesId))) {
        return false;
    }

    // Playlists: in merge, one that is already here is left as it is, the
    // library's copy of a playlist of the service, or one of the same name
    // and songs.
    const PlaylistList existing = replace ? PlaylistList() : playlists();
    const auto songsOf = [](const QList<PlaylistEntry> &entries) {
        QStringList ids;
        for (const PlaylistEntry &entry : entries) {
            ids.append(entry.track.videoId);
        }
        return ids;
    };
    for (const SavedPlaylist &playlist : backup.playlists) {
        const bool known = std::ranges::any_of(existing, [&](const Playlist &p) {
            if (!playlist.remoteId.isEmpty() && p.remoteId == playlist.remoteId) {
                return true;
            }
            return p.name == playlist.data.name.trimmed() && songsOf(playlistEntries(p.id)) == songsOf(playlist.data.entries);
        });
        if (!known && !insertPlaylist(playlist)) {
            return false;
        }
    }

    // History: in merge, plays not there yet, then the oldest let go as usual.
    for (const Play &play : backup.history) {
        const qint64 at = play.playedAt.toMSecsSinceEpoch();
        if (play.track.videoId.isEmpty() || !insertTrackIfNew(play.track)
            || !run(u"INSERT INTO history (video_id, played_at) SELECT ?, ?"
                    " WHERE NOT EXISTS (SELECT 1 FROM history WHERE video_id = ? AND played_at = ?)"_s,
                    {play.track.videoId, at, play.track.videoId, at})) {
            return false;
        }
    }
    if (!run(u"DELETE FROM history WHERE id NOT IN (SELECT id FROM history ORDER BY played_at DESC, id DESC LIMIT ?)"_s, {MaxHistoryPlays})
        || !touchPlaylist(m_favoritesId) || !transaction.commit()) {
        return false;
    }
    announce(m_favoritesId);
    Q_EMIT historyChanged();
    return true;
}

} // namespace DarkMusic::Storage
