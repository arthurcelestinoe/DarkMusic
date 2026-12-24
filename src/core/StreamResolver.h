// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Error.h"
#include "StreamManifest.h"

#include <QFuture>

namespace DarkMusic
{

//! Turns a track id into playable audio URLs. Implementations can be
//! InnerTube, a local cache, a Piped/Invidious instance, a file system...
class StreamResolver
{
public:
    virtual ~StreamResolver() = default;

    virtual QFuture<Result<StreamManifest>> resolve(const QString &videoId) = 0;

    //! Forget anything remembered about this id (e.g. its URLs stopped working).
    virtual void invalidate(const QString &videoId)
    {
        Q_UNUSED(videoId)
    }
};

} // namespace DarkMusic
