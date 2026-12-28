// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CachedAudioResolver.h"

using namespace Qt::StringLiterals;

namespace DarkMusic
{

CachedAudioResolver::CachedAudioResolver(StreamResolver *inner, AudioCache *cache, AudioProxy *proxy, OfflineAudio *offline, QObject *parent)
    : QObject(parent)
    , m_inner(inner)
    , m_cache(cache)
    , m_proxy(proxy)
    , m_offline(offline)
{
    connect(m_proxy, &AudioProxy::downloaded, m_cache, &AudioCache::noteAdded);
}

QFuture<Result<StreamManifest>> CachedAudioResolver::resolve(const QString &videoId)
{
    const auto offline = m_offline ? m_offline->find(videoId) : std::nullopt;
    if (const auto path = offline ? offline : m_cache->find(videoId)) {
        StreamManifest manifest;
        manifest.videoId = videoId;
        manifest.source = offline ? u"offline"_s : u"cache"_s;
        AudioStream stream;
        stream.url = QUrl::fromLocalFile(*path);
        manifest.audio.append(stream);
        return QtFuture::makeReadyValueFuture(Result<StreamManifest>(std::move(manifest)));
    }

    return m_inner->resolve(videoId).then(this, [this, videoId](Result<StreamManifest> result) {
        if (!result || !m_cache->accepts(videoId)) {
            return result;
        }
        auto stream = result->pick(StreamManifest::Quality::High);
        if (!stream) {
            return result;
        }
        const QUrl local = m_proxy->publish({.id = videoId,
                                             .url = stream->url,
                                             .mimeType = stream->mimeType,
                                             .partialPath = m_cache->partialPath(videoId),
                                             .path = m_cache->path(videoId)});
        if (!local.isEmpty()) {
            stream->url = local;
            result->audio = {*stream};
        }
        return result;
    });
}

void CachedAudioResolver::invalidate(const QString &videoId)
{
    m_proxy->forget(videoId);
    m_inner->invalidate(videoId);
}

void CachedAudioResolver::invalidateAudio(const QString &videoId)
{
    invalidate(videoId); // first, so that the new download resolves afresh
    m_cache->remove(videoId);
    if (m_offline) {
        m_offline->redownload(videoId);
    }
}

} // namespace DarkMusic
