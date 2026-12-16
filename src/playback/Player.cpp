#include "Player.h"

#include <QAudioOutput>
#include <QMediaPlayer>


using namespace Qt::StringLiterals;

namespace DarkMusic
{

Player::Player(StreamResolver *resolver, QObject *parent)
    : QObject(parent)
    , m_resolver(resolver)
    , m_media(new QMediaPlayer(this))
    , m_output(new QAudioOutput(this))
{
    m_media->setAudioOutput(m_output);

    connect(m_media, &QMediaPlayer::positionChanged, this, &Player::positionChanged);
    connect(m_media, &QMediaPlayer::durationChanged, this, &Player::durationChanged);
    connect(m_output, &QAudioOutput::volumeChanged, this, &Player::volumeChanged);
    connect(m_media, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState s) {
        if (m_state == State::Loading && s != QMediaPlayer::PlayingState) {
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
                    if ((m_state == State::Playing || m_state == State::Paused) && m_media->playbackState() == QMediaPlayer::StoppedState) {
                        setState(State::Idle);
                    }
                },
                Qt::QueuedConnection);
            break;
        }
    });
    connect(m_media, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status != QMediaPlayer::EndOfMedia || m_state == State::Loading || m_state == State::Error) {
            return;
        }
        // A listener may start the next track from finished(), and with a
        // cached URL it can already be playing when we get back here.
        const quint64 request = m_request;
        Q_EMIT finished();
        if (m_request == request) { // nobody started another track
            setState(State::Idle);
        }
    });
    connect(m_media, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &message) {
        // Usually a stale or rejected URL (403): drop what the resolver
        // remembers and try once more with fresh URLs.
        if (!m_retried && !m_track.videoId.isEmpty()) {
            m_resolver->invalidate(m_track.videoId);
            load(true);
            return;
        }
        setState(State::Error, message);
    });
}

void Player::play(const Track &track)
{
    m_track = track;
    m_started = false;
    Q_EMIT trackChanged();
    load(false);
}

void Player::load(bool isRetry)
{
    m_retried = isRetry;
    m_media->stop();
    setState(State::Loading);

    const quint64 request = ++m_request;
    m_resolver->resolve(m_track.videoId).then(this, [this, request](const Result<StreamManifest> &manifest) {
        if (request != m_request) {
            return; // the user picked another track meanwhile
        }
        if (!manifest) {
            setState(State::Error, manifest.error().message);
            return;
        }
        const auto stream = manifest->pick(StreamManifest::Quality::High);
        m_media->setSource(stream->url);
        m_media->play();
    });
}

void Player::togglePause()
{
    if (m_media->playbackState() == QMediaPlayer::PlayingState) {
        m_media->pause();
    } else if (!m_media->source().isEmpty()) {
        m_media->play();
    }
}

void Player::stop()
{
    ++m_request;
    m_media->stop();
    setState(State::Idle);
}

void Player::seek(qint64 positionMs)
{
    m_media->setPosition(positionMs);
}

qint64 Player::position() const
{
    return m_media->position();
}

qint64 Player::duration() const
{
    return m_media->duration();
}

float Player::volume() const
{
    return m_output->volume();
}

void Player::setVolume(float volume)
{
    m_output->setVolume(volume);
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
