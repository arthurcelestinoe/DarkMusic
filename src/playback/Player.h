// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/StreamResolver.h"
#include "core/Track.h"

#include <QElapsedTimer>
#include <QObject>

#include <array>

class QMediaPlayer;
class QAudioOutput;

namespace DarkMusic
{

//! Plays one track at a time: asks the StreamResolver for a URL, then hands it to
//! QMediaPlayer. Knows nothing about YouTube or queues: whoever owns the queue
//! listens to finished() and calls play() with the next track. To keep the gap
//! short, it can also preload() that track when nearEnd() announces the end.
class Player : public QObject
{
    Q_OBJECT
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString title READ title NOTIFY trackChanged)
    Q_PROPERTY(QString artist READ artist NOTIFY trackChanged)
    Q_PROPERTY(QUrl thumbnail READ thumbnail NOTIFY trackChanged)
    Q_PROPERTY(qint64 position READ position NOTIFY positionChanged)
    Q_PROPERTY(qint64 duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY stateChanged)
    Q_PROPERTY(float volume READ volume WRITE setVolume NOTIFY volumeChanged)

public:
    enum class State { Idle, Loading, Playing, Paused, Error };
    Q_ENUM(State)

    explicit Player(StreamResolver *resolver, QObject *parent = nullptr);

    State state() const { return m_state; }
    QString title() const { return m_track.title; }
    QString artist() const { return m_track.artists.join(QStringLiteral(", ")); }
    QUrl thumbnail() const { return m_track.thumbnail; }
    qint64 position() const;
    qint64 duration() const;
    QString errorString() const { return m_error; }
    float volume() const;
    void setVolume(float volume);

    const Track &currentTrack() const { return m_track; }
    //! nearEnd() was emitted and still holds.
    bool isNearEnd() const { return m_nearEnd; }

    void play(const Track &track);
    //! Gets a track ready so that a play() of it soon after starts at once.
    //! Only a hint: play() works the same without it, or if it failed.
    void preload(const Track &track);
    //! Also works while loading: the track then waits for resume().
    void pause();
    void resume();
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(qint64 positionMs);

    //! The network is back, or changed: a track still waiting for its stream
    //! starts over at once (its requests may hang on the old network), and so
    //! does one that could not be resolved a short while ago.
    void retryLoading();

    //! The wait before the second attempt to resolve a track; each later
    //! attempt waits once more as long.
    void setResolveRetryDelay(int ms) { m_retryDelayMs = ms; }
    //! For tracks resolved from now on.
    void setQuality(StreamManifest::Quality quality) { m_quality = quality; }

Q_SIGNALS:
    void stateChanged();
    void trackChanged();
    void positionChanged();
    void durationChanged();
    void volumeChanged();
    //! Emitted once per play() when audio actually starts.
    void trackStarted(const DarkMusic::Track &track);
    //! The track is about to end: a good time to preload() the next one. Emitted
    //! again if the user seeks back and the end comes near once more.
    void nearEnd();
    //! The track played to its end. play() from here continues without the
    //! player passing through Idle.
    void finished();
    //! The track cannot be played, for reasons of its own (the service
    //! refuses it, its audio will not decode), unlike a network failure,
    //! which retryLoading() gets over. After stateChanged() to Error.
    void unplayable();

private:
    //! A media player and what is loaded in it. One deck plays while the other
    //! holds the preloaded track; play() swaps them.
    struct Deck {
        QMediaPlayer *media = nullptr;
        QAudioOutput *output = nullptr;
        QString videoId; //!< empty: nothing usable in it
        quint64 request = 0; //!< guards against a slow resolve finishing after a newer one
        QElapsedTimer loaded; //!< since the source was set; invalid while resolving
        // Loaded again after an error: as it was then.
        qint64 resumeAt = 0;
        bool resumePaused = false;
    };

    void setUpDeck(Deck &deck);
    //! `resumeAt` and `paused`: where the track was, after an error.
    void load(Deck &deck, const QString &videoId, qint64 resumeAt = 0, bool paused = false);
    void resolve(Deck &deck, quint64 request, int attempt);
    void clearStandby();
    void checkNearEnd(qint64 position);
    void setState(State state, const QString &error = {});

    StreamResolver *m_resolver;
    std::array<Deck, 2> m_decks;
    Deck *m_active = &m_decks[0];
    Deck *m_standby = &m_decks[1];
    Track m_track;
    State m_state = State::Idle;
    QString m_error;
    quint64 m_plays = 0; //!< counts play() and stop(), to notice one made by a listener
    int m_retryDelayMs = 3'000;
    StreamManifest::Quality m_quality = StreamManifest::Quality::High;
    QElapsedTimer m_resolveFailed; //!< since the active track could not be resolved
    bool m_retried = false; //!< one fresh resolve allowed after a playback error
    bool m_started = false;
    bool m_nearEnd = false;
};

} // namespace DarkMusic
