// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDateTime>
#include <QString>

#include <optional>

namespace DarkMusic
{

//! Small persistent settings/tokens (e.g. InnerTube visitorData), optionally expiring.
class KeyValueStore
{
public:
    virtual ~KeyValueStore() = default;

    //! The value, or nullopt if absent or expired.
    virtual std::optional<QString> value(const QString &key) const = 0;
    //! An invalid expiresAt means "never expires".
    virtual void setValue(const QString &key, const QString &value, const QDateTime &expiresAt = {}) = 0;
    virtual void remove(const QString &key) = 0;
};

} // namespace DarkMusic
