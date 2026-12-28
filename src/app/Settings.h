// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QtQmlIntegration>

namespace DarkMusic
{
class KeyValueStore;
}

//! The user's choices, kept in the database. Each is read once and announced
//! when it changes; main.cpp hands it to the service it concerns.
class Settings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App.settings")
    //! Recently played tracks whose audio is kept, so playing them again costs
    //! no data. 0 keeps none.
    Q_PROPERTY(int audioCacheTracks READ audioCacheTracks WRITE setAudioCacheTracks NOTIFY audioCacheTracksChanged)
    Q_PROPERTY(int maxAudioCacheTracks READ maxAudioCacheTracks CONSTANT)
    //! Offline playlists download only on networks that are not metered.
    Q_PROPERTY(bool offlineUnmeteredOnly READ offlineUnmeteredOnly WRITE setOfflineUnmeteredOnly NOTIFY offlineUnmeteredOnlyChanged)

public:
    static constexpr int DefaultAudioCacheTracks = 20;
    //! About 1 GB, at 4 MB a track.
    static constexpr int MaxAudioCacheTracks = 250;

    explicit Settings(DarkMusic::KeyValueStore *store, QObject *parent = nullptr);

    int audioCacheTracks() const { return m_audioCacheTracks; }
    void setAudioCacheTracks(int tracks);
    static int maxAudioCacheTracks() { return MaxAudioCacheTracks; }
    bool offlineUnmeteredOnly() const { return m_offlineUnmeteredOnly; }
    void setOfflineUnmeteredOnly(bool only);

Q_SIGNALS:
    void audioCacheTracksChanged();
    void offlineUnmeteredOnlyChanged();

private:
    int readInt(const QString &key, int fallback, int min, int max) const;

    DarkMusic::KeyValueStore *m_store;
    int m_audioCacheTracks;
    bool m_offlineUnmeteredOnly;
};
