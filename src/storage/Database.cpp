// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Database.h"

#include <QDir>
#include <QFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcStorage, "darkmusic.storage")

namespace DarkMusic::Storage
{

namespace
{
// One entry per schema version. Never edit a released step: append a new one.
const QList<QStringList> Migrations = {
    // 1: initial schema
    {
        u"CREATE TABLE kv (key TEXT PRIMARY KEY, value TEXT NOT NULL, expires_at INTEGER)"_s,
        u"CREATE TABLE stream_cache (video_id TEXT PRIMARY KEY, expires_at INTEGER NOT NULL, manifest TEXT NOT NULL)"_s,
        u"CREATE TABLE tracks (video_id TEXT PRIMARY KEY, title TEXT NOT NULL, artists TEXT NOT NULL, album TEXT NOT NULL DEFAULT '',"
        " duration INTEGER NOT NULL DEFAULT 0, thumbnail TEXT NOT NULL DEFAULT '')"_s,
        u"CREATE TABLE favorites (video_id TEXT PRIMARY KEY REFERENCES tracks(video_id), added_at INTEGER NOT NULL)"_s,
        u"CREATE TABLE history (id INTEGER PRIMARY KEY AUTOINCREMENT, video_id TEXT NOT NULL REFERENCES tracks(video_id),"
        " played_at INTEGER NOT NULL)"_s,
        u"CREATE INDEX history_played_at ON history(played_at DESC)"_s,
    },
    // 2: playlists
    {
        // remote_id: the service's id, for playlists imported from it.
        u"CREATE TABLE playlists (id INTEGER PRIMARY KEY, name TEXT NOT NULL, description TEXT NOT NULL DEFAULT '',"
        " created_at INTEGER NOT NULL, updated_at INTEGER NOT NULL, remote_id TEXT UNIQUE)"_s,
        // One row per occurrence (a track may repeat). Positions are dense from 0;
        // not UNIQUE because renumbering would trip over it mid-statement.
        u"CREATE TABLE playlist_entries (id INTEGER PRIMARY KEY,"
        " playlist_id INTEGER NOT NULL REFERENCES playlists(id) ON DELETE CASCADE,"
        " position INTEGER NOT NULL, video_id TEXT NOT NULL REFERENCES tracks(video_id), added_at INTEGER NOT NULL)"_s,
        u"CREATE INDEX playlist_entries_order ON playlist_entries(playlist_id, position)"_s,
        u"CREATE INDEX playlist_entries_video ON playlist_entries(video_id)"_s,
        u"CREATE INDEX favorites_added_at ON favorites(added_at DESC)"_s,
    },
    // 3: links from a track to its album and artists
    {
        u"ALTER TABLE tracks ADD COLUMN album_id TEXT NOT NULL DEFAULT ''"_s,
        // JSON array, one id per entry of `artists`, '' where none is linked.
        u"ALTER TABLE tracks ADD COLUMN artist_ids TEXT NOT NULL DEFAULT '[]'"_s,
    },
    // 4: playlists whose audio is kept on the device
    {
        u"ALTER TABLE playlists ADD COLUMN offline INTEGER NOT NULL DEFAULT 0"_s,
    },
    // 5: favourites become a playlist, so that they can be sorted, reordered and
    // kept offline like the others
    {
        // '' for the user's own playlists; 'favorites' for the one of favourites.
        u"ALTER TABLE playlists ADD COLUMN kind TEXT NOT NULL DEFAULT ''"_s,
        u"CREATE UNIQUE INDEX playlists_kind ON playlists(kind) WHERE kind <> ''"_s,
        u"INSERT INTO playlists (name, created_at, updated_at, kind)"
        " SELECT 'Favorites', COALESCE(MIN(added_at), CAST(strftime('%s', 'now') AS INTEGER) * 1000),"
        " COALESCE(MAX(added_at), CAST(strftime('%s', 'now') AS INTEGER) * 1000), 'favorites' FROM favorites"_s,
        // In the order they were shown, newest first. (No window functions:
        // older SQLite builds lack them.)
        u"INSERT INTO playlist_entries (playlist_id, position, video_id, added_at)"
        " SELECT (SELECT id FROM playlists WHERE kind = 'favorites'),"
        " (SELECT COUNT(*) FROM favorites n WHERE n.added_at > f.added_at OR (n.added_at = f.added_at AND n.video_id < f.video_id)),"
        " f.video_id, f.added_at FROM favorites f"
        " ORDER BY f.added_at DESC, f.video_id"_s,
        u"DROP TABLE favorites"_s,
    },
};
}

bool exec(QSqlQuery &query)
{
    if (query.exec()) {
        return true;
    }
    qCWarning(lcStorage) << "query failed:" << query.lastQuery() << query.lastError().text();
    return false;
}

Transaction::Transaction(QSqlDatabase db)
    : m_db(std::move(db))
    , m_active(m_db.transaction())
{
    if (!m_active) {
        qCWarning(lcStorage) << "cannot begin transaction:" << m_db.lastError().text();
    }
}

Transaction::~Transaction()
{
    if (m_active) {
        m_db.rollback();
    }
}

bool Transaction::commit()
{
    if (!m_active) {
        return false;
    }
    if (!m_db.commit()) {
        qCWarning(lcStorage) << "commit failed:" << m_db.lastError().text();
        return false; // the destructor rolls back
    }
    m_active = false;
    return true;
}

Database::Database(QString connectionName)
    : m_connectionName(std::move(connectionName))
{
}

Database::~Database()
{
    {
        QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
        db.close();
    }
    QSqlDatabase::removeDatabase(m_connectionName);
}

QString Database::defaultPath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    // The library, history and offline audio are nobody else's business, and
    // the home directory may be readable by other users. (Android keeps app
    // data private anyway.) SQLite gives the -wal and -shm files the database's
    // permissions.
    QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QString path = dir + u"/darkmusic.sqlite"_s;
    if (QFile file(path); file.open(QIODevice::ReadWrite)) {
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    }
    return path;
}

Result<std::unique_ptr<Database>> Database::open(const QString &path)
{
    const QString name = u"darkmusic-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
    std::unique_ptr<Database> database(new Database(name));

    QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, name);
    db.setDatabaseName(path);
    if (!db.open()) {
        return fail(Error::Kind::Config, u"cannot open %1: %2"_s.arg(path, db.lastError().text()));
    }

    {
        // journal_mode returns a row: finish() it, or the open statement makes
        // SQLite refuse every later COMMIT ("SQL statements in progress").
        QSqlQuery pragma(db);
        pragma.exec(u"PRAGMA foreign_keys = ON"_s);
        pragma.exec(u"PRAGMA journal_mode = WAL"_s);
        pragma.finish();
    }

    if (auto migrated = database->migrate(); !migrated) {
        return std::unexpected(migrated.error());
    }
    return database;
}

QSqlDatabase Database::connection() const
{
    return QSqlDatabase::database(m_connectionName);
}

int Database::schemaVersion() const
{
    QSqlQuery query(connection());
    query.exec(u"PRAGMA user_version"_s);
    return query.next() ? query.value(0).toInt() : 0;
}

Result<void> Database::migrate()
{
    QSqlDatabase db = connection();
    // Made by a newer DarkMusic: this one would read and write it by an older
    // schema, and could spoil the library for when the newer one comes back.
    if (const int found = schemaVersion(); found > Migrations.size()) {
        return fail(Error::Kind::Storage,
                    u"the library is from a newer version of DarkMusic (schema %1; this version knows up to %2)"_s.arg(found).arg(Migrations.size()));
    }
    for (int version = schemaVersion(); version < Migrations.size(); ++version) {
        if (!db.transaction()) {
            return fail(Error::Kind::Config, u"migration %1: cannot begin: %2"_s.arg(version + 1).arg(db.lastError().text()));
        }
        {
            QSqlQuery query(db);
            QStringList statements = Migrations.at(version);
            statements.append(u"PRAGMA user_version = %1"_s.arg(version + 1));
            for (const QString &statement : std::as_const(statements)) {
                if (!query.exec(statement)) {
                    const QString error = query.lastError().text();
                    query.finish();
                    db.rollback();
                    return fail(Error::Kind::Config, u"migration %1 failed: %2"_s.arg(version + 1).arg(error));
                }
            }
        }
        if (!db.commit()) {
            const QString error = db.lastError().text();
            db.rollback();
            return fail(Error::Kind::Config, u"migration %1: commit failed: %2"_s.arg(version + 1).arg(error));
        }
    }
    return {};
}

} // namespace DarkMusic::Storage
