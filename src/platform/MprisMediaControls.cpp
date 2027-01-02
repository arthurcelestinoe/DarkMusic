// SPDX-FileCopyrightText: 2027 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "MprisMediaControls.h"

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDir>
#include <QFile>
#include <QLoggingCategory>
#include <QMimeDatabase>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcMpris, "darkmusic.mpris")

namespace DarkMusic::Platform
{

namespace
{
const auto ObjectPath = u"/org/mpris/MediaPlayer2"_s;
const auto RootInterface = u"org.mpris.MediaPlayer2"_s;
const auto PlayerInterface = u"org.mpris.MediaPlayer2.Player"_s;
// A jump further than this from where the song should be is a seek.
constexpr qint64 SeekThresholdMs = 1'000;

QString loopStatusOf(bool repeatTrack)
{
    return repeatTrack ? u"Track"_s : u"None"_s;
}
} // namespace

//! org.mpris.MediaPlayer2: the app.
class MprisRoot : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit)
    Q_PROPERTY(bool CanRaise READ canRaise)
    Q_PROPERTY(bool HasTrackList READ hasTrackList)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ none)
    Q_PROPERTY(QStringList SupportedMimeTypes READ none)

public:
    explicit MprisRoot(MprisMediaControls *controls)
        : QDBusAbstractAdaptor(controls)
        , m_controls(controls)
    {
    }

    bool canQuit() const { return true; }
    bool canRaise() const { return true; }
    bool hasTrackList() const { return false; }
    QString identity() const { return u"DarkMusic"_s; }
    QString desktopEntry() const { return m_controls->desktopEntry(); }
    QStringList none() const { return {}; }

public Q_SLOTS:
    void Raise() { Q_EMIT m_controls->raiseRequested(); }
    void Quit() { Q_EMIT m_controls->quitRequested(); }

private:
    MprisMediaControls *m_controls;
};

//! org.mpris.MediaPlayer2.Player: what plays, and the buttons.
class MprisPlayer : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(QString LoopStatus READ loopStatus WRITE setLoopStatus)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(bool Shuffle READ shuffle WRITE setShuffle)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double MinimumRate READ rate)
    Q_PROPERTY(double MaximumRate READ rate)
    Q_PROPERTY(bool CanGoNext READ canGoNext)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious)
    Q_PROPERTY(bool CanPlay READ hasTrack)
    Q_PROPERTY(bool CanPause READ hasTrack)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ canControl)

public:
    explicit MprisPlayer(MprisMediaControls *controls)
        : QDBusAbstractAdaptor(controls)
        , m_controls(controls)
    {
        connect(controls, &MprisMediaControls::seeked, this, &MprisPlayer::Seeked);
    }

    QString playbackStatus() const { return m_controls->playbackStatus(); }
    QString loopStatus() const { return loopStatusOf(state().repeatTrack); }
    // "Playlist" is not something DarkMusic does: it stops repeating.
    void setLoopStatus(const QString &status) { Q_EMIT m_controls->repeatTrackRequested(status == u"Track"_s); }
    double rate() const { return 1.0; }
    void setRate(double) { } // one speed; the spec lets a player ignore it
    bool shuffle() const { return state().shuffled; }
    void setShuffle(bool shuffled) { Q_EMIT m_controls->shuffleRequested(shuffled); }
    QVariantMap metadata() const { return m_controls->metadata(); }
    double volume() const { return state().volume; }
    void setVolume(double volume) { Q_EMIT m_controls->volumeRequested(std::clamp(volume, 0.0, 1.0)); }
    qlonglong position() const { return m_controls->positionUs(); }
    bool canGoNext() const { return state().canGoNext; }
    bool canGoPrevious() const { return state().canGoPrevious; }
    bool hasTrack() const { return !state().videoId.isEmpty(); }
    bool canSeek() const { return hasTrack() && state().duration > 0; }
    bool canControl() const { return true; }

public Q_SLOTS:
    void Next() { Q_EMIT m_controls->nextRequested(); }
    void Previous() { Q_EMIT m_controls->previousRequested(); }
    void Pause() { Q_EMIT m_controls->pauseRequested(); }
    void PlayPause()
    {
        if (state().status == MediaControls::Status::Playing) {
            Q_EMIT m_controls->pauseRequested();
        } else {
            Q_EMIT m_controls->playRequested();
        }
    }
    void Stop() { Q_EMIT m_controls->stopRequested(); }
    void Play() { Q_EMIT m_controls->playRequested(); }
    void Seek(qlonglong offsetUs)
    {
        if (!canSeek()) {
            return;
        }
        const qint64 target = m_controls->positionUs() / 1000 + offsetUs / 1000;
        if (target >= state().duration) {
            Q_EMIT m_controls->nextRequested(); // as the spec asks
        } else {
            Q_EMIT m_controls->seekRequested(std::max<qint64>(target, 0));
        }
    }
    void SetPosition(const QDBusObjectPath &trackId, qlonglong positionUs)
    {
        // For the song the caller saw: another may play by now.
        if (!canSeek() || trackId.path() != m_controls->trackId() || positionUs < 0 || positionUs / 1000 > state().duration) {
            return;
        }
        Q_EMIT m_controls->seekRequested(positionUs / 1000);
    }
    void OpenUri(const QString &) { } // no URI schemes, as SupportedUriSchemes says

Q_SIGNALS:
    void Seeked(qlonglong positionUs);

private:
    const MediaControls::State &state() const { return m_controls->state(); }

    MprisMediaControls *m_controls;
};

MprisMediaControls::MprisMediaControls(const QString &desktopEntry, QObject *parent)
    : MediaControls(parent)
    , m_desktopEntry(desktopEntry)
{
    m_stateAt.start();
    new MprisRoot(this);
    new MprisPlayer(this);
}

bool MprisMediaControls::offer()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    // The single instance guard makes sure no other DarkMusic holds the name.
    if (!bus.registerObject(ObjectPath, this) || !bus.registerService(u"org.mpris.MediaPlayer2.darkmusic"_s)) {
        qCWarning(lcMpris) << "cannot offer media controls:" << bus.lastError().message();
        return false;
    }
    return true;
}

MprisMediaControls::~MprisMediaControls()
{
    if (!m_coverFile.isEmpty()) {
        QFile::remove(m_coverFile);
    }
}

qint64 MprisMediaControls::positionUs() const
{
    qint64 ms = m_state.position;
    if (m_state.status == Status::Playing) {
        ms += m_stateAt.elapsed();
    }
    if (m_state.duration > 0) {
        ms = std::min(ms, m_state.duration);
    }
    return ms * 1000;
}

QString MprisMediaControls::trackId() const
{
    if (m_state.videoId.isEmpty()) {
        return u"/org/mpris/MediaPlayer2/TrackList/NoTrack"_s;
    }
    // Video ids have "-", which object paths do not allow.
    return u"/io/github/arthurcelestinoe/DarkMusic/track/"_s + QString::fromLatin1(m_state.videoId.toUtf8().toHex());
}

QVariantMap MprisMediaControls::metadata() const
{
    QVariantMap map{{u"mpris:trackid"_s, QVariant::fromValue(QDBusObjectPath(trackId()))}};
    if (m_state.videoId.isEmpty()) {
        return map;
    }
    map.insert(u"xesam:title"_s, m_state.title);
    map.insert(u"xesam:url"_s, QString(u"https://music.youtube.com/watch?v="_s + m_state.videoId));
    if (!m_state.artist.isEmpty()) {
        map.insert(u"xesam:artist"_s, QStringList{m_state.artist});
    }
    if (!m_state.album.isEmpty()) {
        map.insert(u"xesam:album"_s, m_state.album);
    }
    if (m_state.duration > 0) {
        map.insert(u"mpris:length"_s, qlonglong(m_state.duration * 1000));
    }
    if (!m_coverFile.isEmpty()) {
        map.insert(u"mpris:artUrl"_s, QUrl::fromLocalFile(m_coverFile).toString());
    }
    // MPRIS gives lyrics no format; readers of it take LRC when there are times.
    if (!m_state.lyrics.isEmpty()) {
        map.insert(u"xesam:asText"_s, m_state.lyrics);
    }
    return map;
}

QString MprisMediaControls::playbackStatus() const
{
    switch (m_state.status) {
    case Status::Playing:
    case Status::Loading: // about to: the controls show a pause button
        return u"Playing"_s;
    case Status::Paused:
        return u"Paused"_s;
    case Status::Stopped:
        break;
    }
    return u"Stopped"_s;
}

void MprisMediaControls::update(const State &state)
{
    const QString oldStatus = playbackStatus();
    const QVariantMap oldMetadata = metadata();
    const State old = m_state;
    const qint64 expectedMs = positionUs() / 1000;

    m_state = state;
    m_stateAt.start();

    QVariantMap changed;
    if (playbackStatus() != oldStatus) {
        changed.insert(u"PlaybackStatus"_s, playbackStatus());
    }
    if (const QVariantMap now = metadata(); now != oldMetadata) {
        changed.insert(u"Metadata"_s, now);
    }
    if (state.canGoNext != old.canGoNext) {
        changed.insert(u"CanGoNext"_s, state.canGoNext);
    }
    if (state.canGoPrevious != old.canGoPrevious) {
        changed.insert(u"CanGoPrevious"_s, state.canGoPrevious);
    }
    const bool hadTrack = !old.videoId.isEmpty(), hasTrack = !state.videoId.isEmpty();
    if (hasTrack != hadTrack) {
        changed.insert(u"CanPlay"_s, hasTrack);
        changed.insert(u"CanPause"_s, hasTrack);
    }
    if ((hadTrack && old.duration > 0) != (hasTrack && state.duration > 0)) {
        changed.insert(u"CanSeek"_s, hasTrack && state.duration > 0);
    }
    if (!qFuzzyCompare(1.0 + state.volume, 1.0 + old.volume)) {
        changed.insert(u"Volume"_s, state.volume);
    }
    if (state.shuffled != old.shuffled) {
        changed.insert(u"Shuffle"_s, state.shuffled);
    }
    if (state.repeatTrack != old.repeatTrack) {
        changed.insert(u"LoopStatus"_s, loopStatusOf(state.repeatTrack));
    }
    announce(PlayerInterface, changed);

    // The position is not announced, but a jump is; a new song starts where it starts.
    if (hasTrack && state.videoId == old.videoId && qAbs(state.position - expectedMs) > SeekThresholdMs) {
        Q_EMIT seeked(positionUs());
    }
}

void MprisMediaControls::setCover(const QByteArray &image)
{
    // A file rather than the https URL: not every client fetches from the web.
    // A new name each time, or clients keep showing the one they read before.
    const QString old = m_coverFile;
    m_coverFile.clear();
    if (!image.isEmpty()) {
        QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        if (dir.isEmpty()) {
            dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        }
        dir += u"/darkmusic"_s;
        const QString suffix = QMimeDatabase().mimeTypeForData(image).preferredSuffix();
        const QString file = u"%1/cover-%2.%3"_s.arg(dir).arg(++m_covers).arg(suffix.isEmpty() ? u"jpg"_s : suffix);
        QSaveFile out(file);
        if (QDir().mkpath(dir) && out.open(QIODevice::WriteOnly) && out.write(image) == image.size() && out.commit()) {
            m_coverFile = file;
        } else {
            qCWarning(lcMpris) << "cannot write the cover to" << file;
        }
    }
    if (!old.isEmpty()) {
        QFile::remove(old);
    }
    if (m_coverFile != old) {
        announce(PlayerInterface, {{u"Metadata"_s, metadata()}});
    }
}

void MprisMediaControls::announce(const QString &interface, const QVariantMap &changed)
{
    if (changed.isEmpty()) {
        return;
    }
    QDBusMessage signal = QDBusMessage::createSignal(ObjectPath, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
    signal << interface << changed << QStringList();
    QDBusConnection::sessionBus().send(signal);
}

} // namespace DarkMusic::Platform

#include "MprisMediaControls.moc"
