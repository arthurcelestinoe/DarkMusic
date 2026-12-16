#pragma once

#include "core/StreamResolver.h"
#include "core/Track.h"

#include <QObject>

class QMediaPlayer;
class QAudioOutput;

namespace DarkMusic
{

//! Plays one track at a time: asks the StreamResolver for a URL, then hands it to
//! QMediaPlayer. Knows nothing about YouTube or queues: whoever owns the queue
//! listens to finished() and calls play() with the next track.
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

    void play(const Track &track);
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(qint64 positionMs);

Q_SIGNALS:
    void stateChanged();
    void trackChanged();
    void positionChanged();
    void durationChanged();
    void volumeChanged();
    //! Emitted once per play() when audio actually starts.
    void trackStarted(const DarkMusic::Track &track);
    //! The track played to its end. play() from here continues without the
    //! player passing through Idle.
    void finished();

private:
    void setState(State state, const QString &error = {});
    void load(bool isRetry);

    StreamResolver *m_resolver;
    QMediaPlayer *m_media;
    QAudioOutput *m_output;
    Track m_track;
    State m_state = State::Idle;
    QString m_error;
    quint64 m_request = 0; //!< guards against a slow resolve finishing after a newer one
    bool m_retried = false; //!< one fresh resolve allowed after a playback error
    bool m_started = false;
};

} // namespace DarkMusic
