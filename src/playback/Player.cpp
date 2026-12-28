// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Player.h"

#include <QAudioOutput>
#include <QMediaPlayer>
#include <QTimer>

#include <utility>

using namespace Qt::StringLiterals;

namespace DarkMusic
{

// How long before the end the next track is wanted. Android takes about 3 s to
// open a stream on good Wi-Fi; this leaves room for worse, and is short enough
// for the idle connection to survive.
static constexpr qint64 NearEndMs = 30'000;
// A preloaded track older than this (the user paused, or seeked back) is loaded
// again: the server may have closed its connection.
static constexpr qint64 PreloadMaxAgeMs = 60'000;
// Switching between Wi-Fi and mobile data takes the network away for a few
// seconds; a track that starts then would otherwise end playback. With the
// default delay, the last attempt comes about 9 s after the first: on a test
// phone, mobile data had no route for ~4 s after Android reported it connected.
static constexpr int ResolveAttempts = 3;
// A track that failed to resolve this recently starts on its own when the
// network comes back; later, playback starting by itself would surprise.
static constexpr qint64 ResumeAfterFailureMs = 60'000;

Player::Player(StreamResolver *resolver, QObject *parent)
    : QObject(parent)
    , m_resolver(resolver)
{
    for (Deck &deck : m_decks) {
        setUpDeck(deck);
    }
}

void Player::setUpDeck(Deck &deck)
{
    deck.media = new QMediaPlayer(this);
    deck.output = new QAudioOutput(this);
    deck.media->setAudioOutput(deck.output);

    // Only the active deck speaks for the player.
    connect(deck.media, &QMediaPlayer::positionChanged, this, [this, &deck](qint64 position) {
        if (&deck == m_active) {
            Q_EMIT positionChanged();
            checkNearEnd(position);
        }
    });
    connect(deck.media, &QMediaPlayer::durationChanged, this, [this, &deck] {
        if (&deck == m_active) {
            Q_EMIT durationChanged();
        }
    });
    connect(deck.media, &QMediaPlayer::playbackStateChanged, this, [this, &deck](QMediaPlayer::PlaybackState s) {
        if (&deck != m_active || (m_state == State::Loading && s != QMediaPlayer::PlayingState)) {
            return;
        }
        switch (s) {
        case QMediaPlayer::PlayingState:
            setState(State::Playing);
            if (!m_started) {
                m_started = true;
                Q_EMIT trackStarted(m_track);
            }
            break;
        case QMediaPlayer::PausedState:
            setState(State::Paused);
            break;
        case QMediaPlayer::StoppedState:
            // Backends report the end of a track as Stopped plus EndOfMedia, in
            // either order (Android: Stopped first). Decide once both are in, so
            // that moving on to the next track does not flash through Idle.
            QMetaObject::invokeMethod(
                this,
                [this] {
                    if ((m_state == State::Playing || m_state == State::Paused)
                        && m_active->media->playbackState() == QMediaPlayer::StoppedState) {
                        setState(State::Idle);
                    }
                },
                Qt::QueuedConnection);
            break;
        }
    });
    connect(deck.media, &QMediaPlayer::mediaStatusChanged, this, [this, &deck](QMediaPlayer::MediaStatus status) {
        // Not before the new source is set (loaded): stopping the old one also
        // reports LoadedMedia.
        if (status == QMediaPlayer::LoadedMedia && deck.loaded.isValid()) {
            // Before it is loaded, a position may not be taken.
            if (deck.resumeAt > 0) {
                deck.media->setPosition(std::exchange(deck.resumeAt, 0));
            }
            if (std::exchange(deck.resumePaused, false) && &deck == m_active && m_state == State::Loading) {
                setState(State::Paused); // resume() plays it
            }
        }
        if (&deck != m_active || status != QMediaPlayer::EndOfMedia || m_state == State::Loading || m_state == State::Error) {
            return;
        }
        // A listener may start the next track from finished(), and when it was
        // preloaded it can already be playing when we get back here.
        const quint64 plays = m_plays;
        Q_EMIT finished();
        if (m_plays == plays) { // nobody started another track
            m_nearEnd = false;
            setState(State::Idle);
        }
    });
    connect(deck.media, &QMediaPlayer::errorOccurred, this, [this, &deck](QMediaPlayer::Error error, const QString &message) {
        if (deck.videoId.isEmpty()) {
            return;
        }
        // Usually a stale or rejected URL (403): drop what the resolver
        // remembers. Only audio that would not decode costs the copies kept of
        // it: any other error (I/O, the audio device...) may come from a file
        // that is fine, and the offline copy may be all there is.
        const auto forget = [this, error](const QString &videoId) {
            if (error == QMediaPlayer::FormatError) {
                m_resolver->invalidateAudio(videoId);
            } else {
                m_resolver->invalidate(videoId);
            }
        };
        if (&deck != m_active) {
            forget(deck.videoId);
            clearStandby(); // play() will load it the normal way
            return;
        }
        // Try once more with fresh URLs, from where it was: a connection
        // dropped while paused must not start the track again, from 0.
        if (!m_retried) {
            m_retried = true;
            forget(deck.videoId);
            const bool paused = m_state == State::Paused;
            const qint64 position = deck.media->position();
            setState(State::Loading); // Paused would read the stop below as the end
            load(deck, deck.videoId, position, paused);
            return;
        }
        const bool paused = m_state == State::Paused || deck.resumePaused;
        setState(State::Error, message);
        // Only audio that will not decode is the track's own fault: FFmpeg
        // reports a lost connection as a ResourceError. Nor go on to another
        // track from a paused one, which would start playing by itself.
        if (error == QMediaPlayer::FormatError && !paused) {
            Q_EMIT unplayable();
        }
    });
}

void Player::play(const Track &track)
{
    ++m_plays;
    m_track = track;
    m_started = false;
    m_retried = false;
    m_nearEnd = false;

    // Still resolving counts as preloaded: load() starts it when it is done.
    const bool preloaded = !track.videoId.isEmpty() && m_standby->videoId == track.videoId
        && (!m_standby->loaded.isValid() || !m_standby->loaded.hasExpired(PreloadMaxAgeMs));

    setState(State::Loading); // before stopping, which would otherwise look like the end
    if (preloaded) {
        std::swap(m_active, m_standby);
    }
    clearStandby();
    Q_EMIT trackChanged();
    if (!preloaded) {
        load(*m_active, track.videoId);
        return;
    }
    Q_EMIT durationChanged();
    Q_EMIT positionChanged();
    if (m_active->loaded.isValid()) {
        m_active->media->play();
    }
}

void Player::preload(const Track &track)
{
    if (track.videoId.isEmpty()) {
        return;
    }
    if (m_standby->videoId == track.videoId && (!m_standby->loaded.isValid() || !m_standby->loaded.hasExpired(PreloadMaxAgeMs))) {
        return;
    }
    load(*m_standby, track.videoId);
}

void Player::load(Deck &deck, const QString &videoId, qint64 resumeAt, bool paused)
{
    deck.videoId = videoId;
    deck.resumeAt = resumeAt;
    deck.resumePaused = paused;
    deck.loaded.invalidate();
    const quint64 request = ++deck.request;
    deck.media->stop();
    resolve(deck, request, 1);
}

void Player::resolve(Deck &deck, quint64 request, int attempt)
{
    m_resolver->resolve(deck.videoId).then(this, [this, &deck, request, attempt](const Result<StreamManifest> &manifest) {
        if (request != deck.request) {
            return; // the deck was given something else meanwhile
        }
        const auto stream = manifest ? manifest->pick(StreamManifest::Quality::High) : std::nullopt;
        if (!stream && attempt < ResolveAttempts) {
            // Stays Loading meanwhile; another play() or stop() cancels it.
            QTimer::singleShot(m_retryDelayMs * attempt, this, [this, &deck, request, attempt] {
                if (request == deck.request) {
                    resolve(deck, request, attempt + 1);
                }
            });
            return;
        }
        if (!stream) {
            if (&deck == m_active) {
                m_resolveFailed.start();
                const bool paused = m_state == State::Paused || deck.resumePaused;
                setState(State::Error, manifest ? u"No playable audio stream"_s : manifest.error().message);
                if ((manifest || manifest.error().kind != Error::Kind::Network) && !paused) {
                    Q_EMIT unplayable();
                }
            } else {
                clearStandby();
            }
            return;
        }
        deck.loaded.start();
        // setSource() ignores the URL it already has, even if that one failed or
        // its connection is long gone.
        deck.media->setSource({});
        deck.media->setSource(stream->url);
        // The deck may have become the active one since the request, or have been
        // paused.
        // Paused again only once loaded (mediaStatusChanged): the stop an
        // error came with may still be on its way, as the end of the track.
        if (&deck == m_active && m_state == State::Loading && !deck.resumePaused) {
            deck.media->play();
        }
    });
}

void Player::retryLoading()
{
    // A deck without a source is still resolving, or waiting to try again.
    if (!m_standby->videoId.isEmpty() && !m_standby->loaded.isValid()) {
        load(*m_standby, m_standby->videoId, m_standby->resumeAt, m_standby->resumePaused);
    }
    if (m_active->videoId.isEmpty() || m_active->loaded.isValid() || m_state == State::Idle) {
        return; // Idle: stopped while loading
    }
    if (m_state == State::Error) {
        if (!m_resolveFailed.isValid() || m_resolveFailed.hasExpired(ResumeAfterFailureMs)) {
            return;
        }
        setState(State::Loading);
    }
    load(*m_active, m_active->videoId, m_active->resumeAt, m_active->resumePaused);
}

void Player::clearStandby()
{
    m_standby->videoId.clear();
    m_standby->loaded.invalidate();
    ++m_standby->request;
    m_standby->media->stop();
}

void Player::checkNearEnd(qint64 position)
{
    const qint64 length = duration();
    if (length <= 0 || m_state != State::Playing) {
        return;
    }
    const bool nearNow = length - position <= NearEndMs;
    if (nearNow && !m_nearEnd) {
        m_nearEnd = true;
        Q_EMIT nearEnd();
    } else if (!nearNow) {
        m_nearEnd = false;
    }
}

void Player::pause()
{
    if (m_state == State::Playing) {
        m_active->media->pause();
    } else if (m_state == State::Loading) {
        setState(State::Paused);
        if (m_active->loaded.isValid()) {
            m_active->media->pause();
        }
    }
}

void Player::resume()
{
    if (m_state != State::Paused && m_state != State::Loading) {
        return;
    }
    // Reloading after an error, to stay paused (also paused again since): not
    // any more, but play once loaded.
    const bool resumePaused = std::exchange(m_active->resumePaused, false);
    if (m_state == State::Loading && !resumePaused) {
        return; // plays once loaded anyway
    }
    if (m_active->loaded.isValid()) {
        m_active->media->play();
    } else if (m_state == State::Paused) {
        setState(State::Loading); // load() starts it
    }
}

void Player::togglePause()
{
    if (m_state == State::Playing) {
        pause();
    } else {
        resume();
    }
}

void Player::stop()
{
    ++m_plays;
    ++m_active->request;
    m_active->media->stop();
    clearStandby();
    m_nearEnd = false;
    setState(State::Idle);
}

void Player::seek(qint64 positionMs)
{
    m_active->media->setPosition(positionMs);
}

qint64 Player::position() const
{
    return m_active->media->position();
}

qint64 Player::duration() const
{
    return m_active->media->duration();
}

float Player::volume() const
{
    return m_active->output->volume();
}

void Player::setVolume(float volume)
{
    if (qFuzzyCompare(volume, this->volume())) {
        return;
    }
    for (Deck &deck : m_decks) {
        deck.output->setVolume(volume);
    }
    Q_EMIT volumeChanged();
}

void Player::setState(State state, const QString &error)
{
    if (m_state == state && m_error == error) {
        return;
    }
    m_state = state;
    m_error = error;
    Q_EMIT stateChanged();
}

} // namespace DarkMusic
