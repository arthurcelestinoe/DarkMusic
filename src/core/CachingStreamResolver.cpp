// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CachingStreamResolver.h"

namespace DarkMusic
{

CachingStreamResolver::CachingStreamResolver(StreamResolver *inner, StreamCacheStore *cache, QObject *parent)
    : QObject(parent)
    , m_inner(inner)
    , m_cache(cache)
{
}

QFuture<Result<StreamManifest>> CachingStreamResolver::resolve(const QString &videoId)
{
    if (auto cached = m_cache->load(videoId); cached && !cached->isExpired()) {
        return QtFuture::makeReadyValueFuture(Result<StreamManifest>(std::move(*cached)));
    }

    return m_inner->resolve(videoId).then(this, [this](Result<StreamManifest> result) {
        // Only manifests with a known expiry are safe to reuse later.
        if (result && result->expiresAt.isValid()) {
            m_cache->store(*result);
        }
        return result;
    });
}

void CachingStreamResolver::invalidate(const QString &videoId)
{
    m_cache->remove(videoId);
    m_inner->invalidate(videoId);
}

} // namespace DarkMusic
