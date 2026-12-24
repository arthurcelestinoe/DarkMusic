// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "StreamManifest.h"

#include <optional>

namespace DarkMusic
{

//! Persistence for resolved stream manifests (URLs stay valid for hours).
class StreamCacheStore
{
public:
    virtual ~StreamCacheStore() = default;

    virtual std::optional<StreamManifest> load(const QString &videoId) const = 0;
    virtual void store(const StreamManifest &manifest) = 0;
    virtual void remove(const QString &videoId) = 0;
    //! Drops every entry that expired before `now`.
    virtual void prune(const QDateTime &now = QDateTime::currentDateTimeUtc()) = 0;
};

} // namespace DarkMusic
