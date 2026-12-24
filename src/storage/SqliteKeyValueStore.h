// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Database.h"
#include "core/KeyValueStore.h"

namespace DarkMusic::Storage
{

class SqliteKeyValueStore : public KeyValueStore
{
public:
    explicit SqliteKeyValueStore(Database *database);

    std::optional<QString> value(const QString &key) const override;
    void setValue(const QString &key, const QString &value, const QDateTime &expiresAt = {}) override;
    void remove(const QString &key) override;

private:
    Database *m_database;
};

} // namespace DarkMusic::Storage
