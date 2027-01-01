// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Settings.h"

#include "core/KeyValueStore.h"

#include <algorithm>

using namespace Qt::StringLiterals;
using namespace DarkMusic;

static const auto AudioCacheTracksKey = u"audioCache.tracks"_s;
static const auto OfflineUnmeteredOnlyKey = u"offline.unmeteredOnly"_s;
// A word rather than a flag, should more qualities come.
static const auto AudioQualityKey = u"audio.quality"_s;

Settings::Settings(KeyValueStore *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_audioCacheTracks(readInt(AudioCacheTracksKey, DefaultAudioCacheTracks, 0, MaxAudioCacheTracks))
    // Off by default: so far offline playlists download on any network.
    , m_offlineUnmeteredOnly(readInt(OfflineUnmeteredOnlyKey, 0, 0, 1) == 1)
    , m_audioQuality(store->value(AudioQualityKey) == u"low"_s ? DarkMusic::StreamManifest::Quality::Low : DarkMusic::StreamManifest::Quality::High)
{
}

int Settings::readInt(const QString &key, int fallback, int min, int max) const
{
    bool ok = false;
    const int value = m_store->value(key).value_or(QString()).toInt(&ok);
    return ok ? std::clamp(value, min, max) : fallback;
}

void Settings::setAudioCacheTracks(int tracks)
{
    tracks = std::clamp(tracks, 0, MaxAudioCacheTracks);
    if (tracks == m_audioCacheTracks) {
        return;
    }
    m_audioCacheTracks = tracks;
    m_store->setValue(AudioCacheTracksKey, QString::number(tracks));
    Q_EMIT audioCacheTracksChanged();
}

void Settings::setOfflineUnmeteredOnly(bool only)
{
    if (only == m_offlineUnmeteredOnly) {
        return;
    }
    m_offlineUnmeteredOnly = only;
    m_store->setValue(OfflineUnmeteredOnlyKey, only ? u"1"_s : u"0"_s);
    Q_EMIT offlineUnmeteredOnlyChanged();
}

void Settings::setLowAudioQuality(bool low)
{
    if (low == lowAudioQuality()) {
        return;
    }
    m_audioQuality = low ? DarkMusic::StreamManifest::Quality::Low : DarkMusic::StreamManifest::Quality::High;
    m_store->setValue(AudioQualityKey, low ? u"low"_s : u"high"_s);
    Q_EMIT audioQualityChanged();
}

QMap<QString, QString> Settings::values() const
{
    return {
        {AudioCacheTracksKey, QString::number(m_audioCacheTracks)},
        {OfflineUnmeteredOnlyKey, m_offlineUnmeteredOnly ? u"1"_s : u"0"_s},
        {AudioQualityKey, lowAudioQuality() ? u"low"_s : u"high"_s},
    };
}

void Settings::apply(const QMap<QString, QString> &values)
{
    bool ok = false;
    if (const int tracks = values.value(AudioCacheTracksKey).toInt(&ok); ok) {
        setAudioCacheTracks(tracks); // clamps
    }
    if (const QString only = values.value(OfflineUnmeteredOnlyKey); only == u"0"_s || only == u"1"_s) {
        setOfflineUnmeteredOnly(only == u"1"_s);
    }
    if (const QString quality = values.value(AudioQualityKey); quality == u"low"_s || quality == u"high"_s) {
        setLowAudioQuality(quality == u"low"_s);
    }
}
