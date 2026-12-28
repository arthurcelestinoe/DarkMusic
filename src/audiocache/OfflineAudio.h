// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/OfflineTracks.h"
#include "core/StreamResolver.h"

#include <QDir>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QTimer>

#include <functional>

#include <optional>

class QFile;
class QNetworkAccessManager;
class QNetworkReply;

namespace DarkMusic
{

class AudioCache;

//! The audio of tracks the user keeps on the device (offline playlists). Unlike
//! AudioCache, nothing here goes on its own: a file stays as long as its track
//! is wanted. The directory is the only record of what has been downloaded.
//!
//! Downloads one track at a time, in the order wanted, and tries again later
//! what failed (no network, a stream that would not resolve).
class OfflineAudio : public OfflineTracks
{
    Q_OBJECT
public:
    //! `cache` (optional) saves downloading what was played lately.
    OfflineAudio(const QString &directory, StreamResolver *resolver, AudioCache *cache = nullptr, QObject *parent = nullptr);
    ~OfflineAudio() override;

    //! The complete audio of a track, if it is kept.
    std::optional<QString> find(const QString &videoId) const;
    bool isAvailable(const QString &videoId) const override { return find(videoId).has_value(); }

    void setWanted(const QStringList &videoIds) override;
    QStringList wanted() const { return m_wanted; }
    //! Wanted and not downloaded yet.
    int pendingCount() const;

    //! Its file would not decode: download it again. Until then the file is
    //! not offered, but it stays, and replaced only by a complete download.
    //! Not remembered across runs, in case the fault was not the file's.
    void redownload(const QString &videoId);

    //! The network changed: connections made on the old one may hang, so drop
    //! them and start over (keeping what was received).
    void resetNetwork();

    bool isOutOfSpace() const override { return m_outOfSpace; }
    //! Held, nothing is downloaded (the download under way stops), though
    //! tracks are still copied from the audio cache, which costs no data.
    void setHeld(bool held);
    bool isHeld() const override { return m_held; }

    //! Before trying again what failed, the first time; it grows while
    //! nothing succeeds. Shortened by tests.
    void setRetryDelay(int ms);
    //! For downloads from now on: tracks already offline stay as they are.
    void setQuality(StreamManifest::Quality quality) { m_quality = quality; }
    //! Bytes free where the files go. Replaced by tests.
    void setFreeSpace(std::function<qint64()> freeSpace) { m_freeSpace = std::move(freeSpace); }

private:
    void next();
    void download(const QString &videoId, const QUrl &url);
    void receive();
    void restart();
    void finished();
    void stop();
    void giveUp(const QString &videoId);
    bool isSafe(const QString &videoId) const;
    QString path(const QString &videoId) const;
    QString partialPath(const QString &videoId) const;
    bool keep(const QString &videoId);
    bool hasRoomFor(qint64 bytes);
    void setOutOfSpace(bool outOfSpace);

    QDir m_dir;
    StreamResolver *m_resolver;
    AudioCache *m_cache;
    QNetworkAccessManager *m_network = nullptr;
    QStringList m_wanted;
    //! Failed this round: tried again when m_retry fires.
    QSet<QString> m_failed;
    //! Files that would not decode, to be replaced.
    QSet<QString> m_stale;
    QTimer m_retry;
    int m_retryDelay; //!< the first one
    std::function<qint64()> m_freeSpace;
    bool m_outOfSpace = false;
    bool m_held = false;
    StreamManifest::Quality m_quality = StreamManifest::Quality::High;
    QTimer m_spaceCheck;

    // The download under way, if any.
    QString m_current;
    quint64 m_request = 0; //!< counts resolves, so a stale answer is told apart
    QUrl m_url;
    QPointer<QNetworkReply> m_reply;
    QFile *m_file = nullptr;
    qint64 m_received = 0;
    qint64 m_total = -1;
    int m_resumes = 0; //!< in a row, without receiving anything
    QTimer m_resume;
};

} // namespace DarkMusic
