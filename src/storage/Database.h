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
