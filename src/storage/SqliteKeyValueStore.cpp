// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SqliteKeyValueStore.h"

#include <QSqlQuery>
#include <QVariant>

using namespace Qt::StringLiterals;

namespace DarkMusic::Storage
{

SqliteKeyValueStore::SqliteKeyValueStore(Database *database)
    : m_database(database)
{
}

std::optional<QString> SqliteKeyValueStore::value(const QString &key) const
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"SELECT value FROM kv WHERE key = ? AND (expires_at IS NULL OR expires_at > ?)"_s);
    query.addBindValue(key);
    query.addBindValue(QDateTime::currentSecsSinceEpoch());
    if (exec(query) && query.next()) {
        return query.value(0).toString();
    }
    return std::nullopt;
}

void SqliteKeyValueStore::setValue(const QString &key, const QString &value, const QDateTime &expiresAt)
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"INSERT OR REPLACE INTO kv (key, value, expires_at) VALUES (?, ?, ?)"_s);
    query.addBindValue(key);
    query.addBindValue(value);
    query.addBindValue(expiresAt.isValid() ? QVariant(expiresAt.toSecsSinceEpoch()) : QVariant());
    exec(query);
}

void SqliteKeyValueStore::remove(const QString &key)
{
    QSqlQuery query(m_database->connection());
    query.prepare(u"DELETE FROM kv WHERE key = ?"_s);
    query.addBindValue(key);
    exec(query);
}

} // namespace DarkMusic::Storage
