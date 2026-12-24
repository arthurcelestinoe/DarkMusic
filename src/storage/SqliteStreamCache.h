// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Database.h"
#include "core/StreamCacheStore.h"

#include <QByteArray>

namespace DarkMusic::Storage
{

class SqliteStreamCache : public StreamCacheStore
{
public:
    explicit SqliteStreamCache(Database *database);

    std::optional<StreamManifest> load(const QString &videoId) const override;
    void store(const StreamManifest &manifest) override;
    void remove(const QString &videoId) override;
    void prune(const QDateTime &now = QDateTime::currentDateTimeUtc()) override;

private:
    Database *m_database;
};

// Exposed for tests.
QByteArray manifestToJson(const StreamManifest &manifest);
std::optional<StreamManifest> manifestFromJson(const QByteArray &json);

} // namespace DarkMusic::Storage
