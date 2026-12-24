// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "StreamCacheStore.h"
#include "StreamResolver.h"

#include <QObject>

namespace DarkMusic
{

//! Decorator: answers from the cache while the stored URLs are still valid,
//! otherwise asks the wrapped resolver and remembers its answer.
class CachingStreamResolver : public QObject, public StreamResolver
{
    Q_OBJECT
public:
    CachingStreamResolver(StreamResolver *inner, StreamCacheStore *cache, QObject *parent = nullptr);

    QFuture<Result<StreamManifest>> resolve(const QString &videoId) override;
    void invalidate(const QString &videoId) override;

private:
    StreamResolver *m_inner;
    StreamCacheStore *m_cache;
};

} // namespace DarkMusic
