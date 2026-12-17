#pragma once

#include "AudioCache.h"
#include "AudioProxy.h"
#include "core/StreamResolver.h"

#include <QObject>

namespace DarkMusic
{

//! Decorator: plays tracks from the audio cache, without any network, and has
//! the others recorded into it as they play.
class CachedAudioResolver : public QObject, public StreamResolver
{
    Q_OBJECT
public:
    CachedAudioResolver(StreamResolver *inner, AudioCache *cache, AudioProxy *proxy, QObject *parent = nullptr);

    QFuture<Result<StreamManifest>> resolve(const QString &videoId) override;
    //! Also drops the cached audio: the player could not play it.
    void invalidate(const QString &videoId) override;

private:
    StreamResolver *m_inner;
    AudioCache *m_cache;
    AudioProxy *m_proxy;
};

} // namespace DarkMusic
