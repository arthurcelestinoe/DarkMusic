// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Error.h"

#include <QLoggingCategory>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QString>

#include <memory>

Q_DECLARE_LOGGING_CATEGORY(lcStorage)

namespace DarkMusic::Storage
{

//! Runs a prepared query, logging the SQL error if it fails.
bool exec(QSqlQuery &query);

//! All-or-nothing: rolls back unless commit() was called and succeeded.
class Transaction
{
public:
    explicit Transaction(QSqlDatabase db);
    ~Transaction();
    Transaction(const Transaction &) = delete;
    Transaction &operator=(const Transaction &) = delete;

    bool isActive() const { return m_active; }
    bool commit();

private:
    QSqlDatabase m_db;
    bool m_active = false;
};

//! Owns one SQLite connection and keeps its schema up to date.
//! All stores share it; use it from the thread that opened it.
class Database
{
public:
    //! Opens (creating if needed) and migrates. ":memory:" gives a throwaway database.
    static Result<std::unique_ptr<Database>> open(const QString &path);

    //! <AppDataLocation>/darkmusic.sqlite, creating the directory if needed.
    static QString defaultPath();

    ~Database();
    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    QSqlDatabase connection() const;
    int schemaVersion() const;

private:
    explicit Database(QString connectionName);
    Result<void> migrate();

    QString m_connectionName;
};

} // namespace DarkMusic::Storage
