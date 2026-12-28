// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// The player on short local sound files: no network, no YouTube.

#include "FakeAudio.h"
#include "playback/Player.h"

#include <QMediaPlayer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;
using namespace DarkMusic;

namespace
{
Track track(const QString &id)
{
    Track t;
    t.videoId = id;
    t.title = id;
    return t;
}

} // namespace

class PlaybackTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    std::unique_ptr<FakeResolver> m_resolver;
    std::unique_ptr<Player> m_player;

private Q_SLOTS:
    void initTestCase()
    {
        writeSilence(m_dir.filePath(u"short.wav"_s), 700);
        writeSilence(m_dir.filePath(u"long.wav"_s), 60'000);
        QFile garbage(m_dir.filePath(u"garbage.wav"_s));
        QVERIFY(garbage.open(QIODevice::WriteOnly));
        garbage.write(QByteArray(4096, 'x'));
    }

    void init()
    {
        m_resolver = std::make_unique<FakeResolver>();
        m_resolver->urls[u"short"_s] = QUrl::fromLocalFile(m_dir.filePath(u"short.wav"_s));
        m_resolver->urls[u"long"_s] = QUrl::fromLocalFile(m_dir.filePath(u"long.wav"_s));
        m_resolver->urls[u"broken"_s] = QUrl::fromLocalFile(m_dir.filePath(u"missing.wav"_s));
        m_resolver->urls[u"garbage"_s] = QUrl::fromLocalFile(m_dir.filePath(u"garbage.wav"_s));
        m_player = std::make_unique<Player>(m_resolver.get());
        m_player->setResolveRetryDelay(50);
    }

    void cleanup()
    {
        m_player.reset();
        m_resolver.reset();
    }

    void movesToPreloadedTrack()
    {
        QSignalSpy started(m_player.get(), &Player::trackStarted);
        QList<Player::State> states;
        connect(m_player.get(), &Player::stateChanged, this, [&] {
            states.append(m_player->state());
        });
        connect(m_player.get(), &Player::nearEnd, this, [this] {
            m_player->preload(track(u"long"_s));
        });
        connect(m_player.get(), &Player::finished, this, [this] {
            m_player->play(track(u"long"_s));
        });

        m_player->play(track(u"short"_s));
        QTRY_COMPARE_WITH_TIMEOUT(started.count(), 2, 5000);
        QCOMPARE(m_player->title(), u"long"_s);
        QCOMPARE(m_player->state(), Player::State::Playing);
        QTRY_COMPARE(m_player->duration(), 60'000);
        // Resolved once, ahead of time, and not again to play it.
        QCOMPARE(m_resolver->resolved, (QStringList{u"short"_s, u"long"_s}));
        QTest::qWait(300);
        QCOMPARE(m_player->state(), Player::State::Playing);
        QVERIFY(!states.contains(Player::State::Idle));
    }

    void playsWhilePreloadIsResolving()
    {
        m_player->play(track(u"long"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
        m_resolver->manual = true;
        m_player->preload(track(u"short"_s));
        m_player->play(track(u"short"_s));
        QCOMPARE(m_player->state(), Player::State::Loading);
        m_resolver->answer();
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
        QCOMPARE(m_player->title(), u"short"_s);
        QCOMPARE(m_resolver->resolved.count(u"short"_s), 1);
    }

    // Audio focus can be lost (a call) before the track is ready.
    void pauseWhileLoading()
    {
        m_resolver->manual = true;
        m_player->play(track(u"long"_s));
        m_player->pause();
        QCOMPARE(m_player->state(), Player::State::Paused);
        m_resolver->answer();
        QTest::qWait(200);
        QCOMPARE(m_player->state(), Player::State::Paused);
        QCOMPARE(m_player->position(), 0);
        m_player->resume();
        QTRY_COMPARE(m_player->state(), Player::State::Playing);

        // Resumed before it is ready.
        m_player->play(track(u"long"_s));
        m_player->pause();
        m_player->resume();
        QCOMPARE(m_player->state(), Player::State::Loading);
        m_resolver->answer();
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
    }

    void preloadForAnotherTrackIsDropped()
    {
        m_resolver->urls[u"other"_s] = m_resolver->urls[u"long"_s];
        m_player->play(track(u"long"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
        m_resolver->manual = true;
        m_player->preload(track(u"short"_s));
        m_player->play(track(u"other"_s));
        m_resolver->answer(); // both; only the chosen one may play
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
        QCOMPARE(m_player->title(), u"other"_s);
        QTRY_COMPARE(m_player->duration(), 60'000);
    }

    void failedPreloadDoesNotDisturb()
    {
        m_player->play(track(u"long"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
        m_player->preload(track(u"broken"_s));
        QTRY_COMPARE(m_resolver->invalidated, QStringList{u"broken"_s});
        QCOMPARE(m_player->state(), Player::State::Playing);

        // Its URL works now: played the normal way.
        m_resolver->urls[u"broken"_s] = m_resolver->urls[u"long"_s];
        m_player->play(track(u"broken"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
        QCOMPARE(m_resolver->resolved.count(u"broken"_s), 2);
    }

    void retriesOnceThenFails()
    {
        m_player->play(track(u"broken"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Error);
        QCOMPARE(m_resolver->resolved.count(u"broken"_s), 2);
    }

    // E.g. while the phone moves from Wi-Fi to mobile data.
    void retriesResolveWhileOffline()
    {
        QList<Player::State> states;
        connect(m_player.get(), &Player::stateChanged, this, [&] {
            states.append(m_player->state());
        });
        m_resolver->failures[u"long"_s] = 2;
        m_player->play(track(u"long"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
        QCOMPARE(m_resolver->resolved.count(u"long"_s), 3);
        QVERIFY(!states.contains(Player::State::Error));
    }

    void givesUpResolvingAfterThreeAttempts()
    {
        m_resolver->failures[u"long"_s] = 100;
        m_player->play(track(u"long"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Error);
        QCOMPARE(m_player->errorString(), u"offline"_s);
        QTest::qWait(300);
        QCOMPARE(m_resolver->resolved.count(u"long"_s), 3);
    }

    void anotherTrackCancelsRetries()
    {
        m_player->setResolveRetryDelay(200);
        m_resolver->failures[u"long"_s] = 100;
        m_player->play(track(u"long"_s));
        QCOMPARE(m_player->state(), Player::State::Loading);
        m_player->play(track(u"short"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
        QTest::qWait(700);
        QCOMPARE(m_resolver->resolved.count(u"long"_s), 1);
    }

    void stopCancelsRetries()
    {
        m_player->setResolveRetryDelay(200);
        m_resolver->failures[u"long"_s] = 100;
        m_player->play(track(u"long"_s));
        m_player->stop();
        QTest::qWait(700);
        QCOMPARE(m_resolver->resolved.count(u"long"_s), 1);
        QCOMPARE(m_player->state(), Player::State::Idle);
    }

    // The network changed while resolving: the request may hang on the old one.
    void networkChangeRestartsResolve()
    {
        m_resolver->manual = true;
        m_player->play(track(u"long"_s));
        m_player->retryLoading();
        QCOMPARE(m_resolver->resolved.count(u"long"_s), 2);
        m_resolver->answer(); // both; only the newer request may play
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
        m_player->retryLoading(); // has its stream: nothing to do
        QCOMPARE(m_resolver->resolved.count(u"long"_s), 2);
    }

    void networkChangeSkipsTheWaitBeforeRetrying()
    {
        m_player->setResolveRetryDelay(60'000);
        m_resolver->failures[u"long"_s] = 1;
        m_player->play(track(u"long"_s));
        QCOMPARE(m_player->state(), Player::State::Loading);
        m_player->retryLoading();
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
    }

    void networkBackResumesRecentFailure()
    {
        m_resolver->failures[u"long"_s] = 3;
        m_player->play(track(u"long"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Error);
        m_player->retryLoading();
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
    }

    void networkChangeLeavesStoppedAndBrokenTracksAlone()
    {
        m_resolver->manual = true;
        m_player->play(track(u"long"_s));
        m_player->stop();
        m_player->retryLoading();
        QCOMPARE(m_resolver->resolved.count(u"long"_s), 1);
        m_resolver->answer();

        // Resolved, but the player cannot play it: not the network's fault.
        m_resolver->manual = false;
        m_player->play(track(u"broken"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Error);
        m_player->retryLoading();
        QTest::qWait(200);
        QCOMPARE(m_player->state(), Player::State::Error);
        QCOMPARE(m_resolver->resolved.count(u"broken"_s), 2);
    }

    void errorWhilePausedKeepsItPausedWhereItWas()
    {
        m_player->play(track(u"long"_s));
        QTRY_VERIFY(m_player->state() == Player::State::Playing && m_player->position() > 0);
        m_player->seek(10'000);
        QTRY_VERIFY(m_player->position() >= 10'000);
        m_player->pause();
        QTRY_COMPARE(m_player->state(), Player::State::Paused);

        // The connection dropped while paused, say.
        QMediaPlayer *active = nullptr;
        for (QMediaPlayer *media : m_player->findChildren<QMediaPlayer *>()) {
            if (media->source() == m_resolver->urls[u"long"_s] && media->mediaStatus() != QMediaPlayer::NoMedia) {
                active = media;
            }
        }
        QVERIFY(active);
        Q_EMIT active->errorOccurred(QMediaPlayer::NetworkError, u"connection lost"_s);
        QTRY_COMPARE(m_resolver->resolved.count(u"long"_s), 2);
        QTRY_COMPARE(m_player->state(), Player::State::Paused);
        QTest::qWait(300); // and does not start on its own
        QCOMPARE(m_player->state(), Player::State::Paused);
        QVERIFY(m_player->position() >= 9'000);

        m_player->resume();
        QTRY_VERIFY(m_player->state() == Player::State::Playing && m_player->position() > 10'000);
    }

    //! Plays "long", pauses it at 10 s and has its connection drop. Then the
    //! service refuses it, if `refused`.
    void dropWhilePaused(bool refused = false)
    {
        m_player->play(track(u"long"_s));
        m_resolver->answer(); // if it is told when to
        QTRY_VERIFY(m_player->state() == Player::State::Playing && m_player->position() > 0);
        m_player->seek(10'000);
        QTRY_VERIFY(m_player->position() >= 10'000);
        m_player->pause();
        QTRY_COMPARE(m_player->state(), Player::State::Paused);
        for (QMediaPlayer *media : m_player->findChildren<QMediaPlayer *>()) {
            if (media->source() == m_resolver->urls[u"long"_s] && media->mediaStatus() != QMediaPlayer::NoMedia) {
                if (refused) {
                    m_resolver->unplayable.insert(u"long"_s);
                }
                Q_EMIT media->errorOccurred(QMediaPlayer::NetworkError, u"connection lost"_s);
                return;
            }
        }
        QFAIL("no media player with the track");
    }

    void playWhileReloadingAPausedTrack()
    {
        m_resolver->manual = true;
        dropWhilePaused();
        QTRY_COMPARE(m_resolver->pending.size(), 1);
        QCOMPARE(m_player->state(), Player::State::Loading);

        m_player->resume(); // before it is loaded again: plays once it is
        m_resolver->answer();
        QTRY_VERIFY(m_player->state() == Player::State::Playing && m_player->position() > 10'000);
    }

    void pauseAndPlayWhileReloadingAPausedTrack()
    {
        m_resolver->manual = true;
        dropWhilePaused();
        QTRY_COMPARE(m_resolver->pending.size(), 1);
        m_player->pause();
        QCOMPARE(m_player->state(), Player::State::Paused);
        m_player->resume();
        m_resolver->answer();
        QTRY_VERIFY(m_player->state() == Player::State::Playing && m_player->position() > 10'000);
    }

    void aPausedTrackDoesNotGiveWayToTheNext()
    {
        // Going on to the next track would start playing it: not while paused,
        // even when the track cannot be had any more.
        QSignalSpy unplayable(m_player.get(), &Player::unplayable);
        m_resolver->unplayable.insert(u"never"_s);
        dropWhilePaused(true);
        QTRY_COMPARE(m_player->state(), Player::State::Error);
        QTest::qWait(100);
        QCOMPARE(unplayable.count(), 0);

        // Playing, it does.
        m_player->play(track(u"never"_s));
        QTRY_COMPARE(unplayable.count(), 1);
    }

    void onlyUndecodableAudioCostsItsCopies()
    {
        // Cannot be read (as an I/O error, or the audio device failing, would
        // be): its URLs are dropped, the copies kept of it are not.
        m_player->play(track(u"broken"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Error);
        QVERIFY(m_resolver->invalidated.contains(u"broken"_s));
        QVERIFY(m_resolver->invalidatedAudio.isEmpty());

        // Read, but not audio: worth fetching again.
        m_player->play(track(u"garbage"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Error);
        QCOMPARE(m_resolver->invalidatedAudio, QStringList{u"garbage"_s});
    }

    void nearEndAgainAfterSeekingBack()
    {
        QSignalSpy nearEnd(m_player.get(), &Player::nearEnd);
        m_player->play(track(u"long"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
        QTest::qWait(200);
        QCOMPARE(nearEnd.count(), 0);
        m_player->seek(50'000);
        QTRY_COMPARE(nearEnd.count(), 1);
        m_player->seek(5'000);
        QTRY_VERIFY(m_player->position() < 10'000);
        QTest::qWait(200);
        m_player->seek(50'000);
        QTRY_COMPARE(nearEnd.count(), 2);
    }

    void stopForgetsPreload()
    {
        m_player->play(track(u"long"_s));
        QTRY_COMPARE(m_player->state(), Player::State::Playing);
        m_resolver->manual = true;
        m_player->preload(track(u"short"_s));
        m_player->stop();
        m_resolver->answer();
        QTest::qWait(200);
        QCOMPARE(m_player->state(), Player::State::Idle);
    }
};

QTEST_GUILESS_MAIN(PlaybackTest)
#include "playback_test.moc"
