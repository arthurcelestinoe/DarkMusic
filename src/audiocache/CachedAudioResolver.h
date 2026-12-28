// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "AudioCache.h"
#include "AudioProxy.h"
#include "OfflineAudio.h"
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
    //! `offline` (optional): tracks kept on the device, played first.
    CachedAudioResolver(StreamResolver *inner, AudioCache *cache, AudioProxy *proxy, OfflineAudio *offline = nullptr, QObject *parent = nullptr);

    QFuture<Result<StreamManifest>> resolve(const QString &videoId) override;
    //! The stream it downloads into the cache. Tracks already there stay as they are.
    void setQuality(StreamManifest::Quality quality) { m_quality = quality; }
    //! Also drops the saved audio (cached or offline, which is downloaded
    //! again): the player could not play it.
    void invalidate(const QString &videoId) override;
    void invalidateAudio(const QString &videoId) override;

private:
    StreamResolver *m_inner;
    AudioCache *m_cache;
    AudioProxy *m_proxy;
    OfflineAudio *m_offline;
    StreamManifest::Quality m_quality = StreamManifest::Quality::High;
};

} // namespace DarkMusic
