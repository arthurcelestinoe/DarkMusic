// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "OfflineAudio.h"

#include "AudioCache.h"

#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QStorageInfo>

#include <algorithm>
#include <limits>
#include <utility>

using namespace Qt::StringLiterals;

namespace DarkMusic
{

namespace
{
constexpr int MaxResumes = 5;
constexpr int ResumeDelayMs = 1'000;
constexpr int StallTimeoutMs = 15'000;
// Failures are mostly the network being away: no point in hammering it, and
// less so the longer it lasts.
constexpr int RetryDelayMs = 60'000;
constexpr int MaxRetryDelayMs = 30 * 60'000;
// Left free for the rest of the device, as AudioCache does: a full disk breaks
// other apps, and the system.
constexpr qint64 MinFreeBytes = 200LL * 1024 * 1024;
// Room is looked for again this often, besides whenever what is wanted changes.
constexpr int SpaceCheckMs = 10 * 60'000;
}

OfflineAudio::OfflineAudio(const QString &directory, StreamResolver *resolver, AudioCache *cache, QObject *parent)
    : OfflineTracks(parent)
    , m_dir(directory)
    , m_resolver(resolver)
    , m_cache(cache)
    , m_network(new QNetworkAccessManager(this))
{
    m_dir.mkpath(u"."_s);
    // A download cut short by the app closing starts over: nothing says which
    // URL, or which file, its bytes came from.
    for (const QString &name : m_dir.entryList({u"*.part"_s}, QDir::Files)) {
        m_dir.remove(name);
    }
    m_retryDelay = RetryDelayMs;
    m_retry.setSingleShot(true);
    m_retry.setInterval(RetryDelayMs);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        m_failed.clear();
        // Should this round fail too, wait longer before the next.
        m_retry.setInterval(std::min(m_retry.interval() * 2, std::max(m_retryDelay, MaxRetryDelayMs)));
        next();
    });
    m_freeSpace = [this] {
        const QStorageInfo disk(m_dir);
        return disk.isValid() ? disk.bytesAvailable() : std::numeric_limits<qint64>::max();
    };
    m_spaceCheck.setInterval(SpaceCheckMs);
    connect(&m_spaceCheck, &QTimer::timeout, this, &OfflineAudio::next);
    m_resume.setSingleShot(true);
    m_resume.setInterval(ResumeDelayMs);
    connect(&m_resume, &QTimer::timeout, this, [this] {
        if (!m_current.isEmpty()) {
            download(m_current, m_url);
        }
    });
}

OfflineAudio::~OfflineAudio()
{
    stop();
}

void OfflineAudio::setRetryDelay(int ms)
{
    m_retryDelay = ms;
    m_retry.setInterval(ms);
}

bool OfflineAudio::hasRoomFor(qint64 bytes)
{
    const bool room = m_freeSpace() - std::max<qint64>(bytes, 0) > MinFreeBytes;
    setOutOfSpace(!room);
    return room;
}

void OfflineAudio::setOutOfSpace(bool outOfSpace)
{
    if (outOfSpace == m_outOfSpace) {
        return;
    }
    m_outOfSpace = outOfSpace;
    if (outOfSpace) {
        m_spaceCheck.start();
    } else {
        m_spaceCheck.stop();
    }
    Q_EMIT changed();
}

bool OfflineAudio::isSafe(const QString &videoId) const
{
    // Ids come from the network and become file names.
    static const QRegularExpression pattern(u"\\A[A-Za-z0-9_-]{1,64}\\z"_s);
    return pattern.match(videoId).hasMatch();
}

QString OfflineAudio::path(const QString &videoId) const
{
    return m_dir.absoluteFilePath(videoId + u".audio"_s);
}

QString OfflineAudio::partialPath(const QString &videoId) const
{
    return m_dir.absoluteFilePath(videoId + u".part"_s);
}

std::optional<QString> OfflineAudio::find(const QString &videoId) const
{
    if (!isSafe(videoId) || m_stale.contains(videoId) || !QFile::exists(path(videoId))) {
        return std::nullopt;
    }
    return path(videoId);
}

int OfflineAudio::pendingCount() const
{
    return int(std::ranges::count_if(m_wanted, [this](const QString &id) {
        return !find(id);
    }));
}

void OfflineAudio::setWanted(const QStringList &videoIds)
{
    QStringList wanted;
    for (const QString &id : videoIds) {
        if (isSafe(id) && !wanted.contains(id)) {
            wanted.append(id);
        }
    }
    m_wanted = wanted;
    const QSet<QString> keep(wanted.cbegin(), wanted.cend());
    m_failed.intersect(keep);
    m_stale.intersect(keep);
    if (!m_current.isEmpty() && !keep.contains(m_current)) {
        stop();
    }

    bool removed = false;
    for (const QString &name : m_dir.entryList({u"*.audio"_s}, QDir::Files)) {
        if (!keep.contains(name.chopped(6))) {
            removed = m_dir.remove(name) || removed;
        }
    }
    if (removed) {
        Q_EMIT changed();
    }
    next();
}

void OfflineAudio::redownload(const QString &videoId)
{
    if (find(videoId)) {
        m_stale.insert(videoId);
        Q_EMIT changed();
    }
    next();
}

bool OfflineAudio::keep(const QString &videoId)
{
    // Only now does a complete download replace a file that would not decode.
    QFile::remove(path(videoId));
    if (!QFile::rename(partialPath(videoId), path(videoId))) {
        return false;
    }
    m_stale.remove(videoId);
    m_retry.setInterval(m_retryDelay); // something works again
    return true;
}

void OfflineAudio::setHeld(bool held)
{
    if (held == m_held) {
        return;
    }
    m_held = held;
    if (held && !m_current.isEmpty()) {
        stop(); // what it had is let go: a partial file is not resumed
    }
    Q_EMIT changed();
    next();
}

void OfflineAudio::resetNetwork()
{
    const bool downloading = m_reply;
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    m_network->deleteLater();
    m_network = new QNetworkAccessManager(this);
    // A new network may well work where the old one failed.
    m_failed.clear();
    if (downloading) {
        m_resumes = 0;
        download(m_current, m_url);
    } else {
        next();
    }
}

void OfflineAudio::next()
{
    // Copies from the cache are quick: go on with the next track at once.
    while (m_current.isEmpty()) {
        QString id;
        std::optional<QString> cached;
        for (const QString &candidate : std::as_const(m_wanted)) {
            if (m_failed.contains(candidate) || find(candidate)) {
                continue;
            }
            cached = m_cache ? m_cache->find(candidate) : std::nullopt;
            if (!m_held || cached) {
                id = candidate;
                break;
            }
        }
        if (id.isEmpty()) {
            if (!m_held) {
                setOutOfSpace(false); // nothing more to put anywhere
            }
            return;
        }
        // Waits for room rather than trying track after track, and again a
        // minute later: a full disk does not go away by itself.
        if (!hasRoomFor(cached ? QFileInfo(*cached).size() : 0)) {
            return;
        }

        if (cached) {
            QFile::remove(partialPath(id));
            if (QFile::copy(*cached, partialPath(id)) && keep(id)) {
                Q_EMIT changed();
                continue;
            }
            QFile::remove(partialPath(id));
        }

        m_current = id;
        m_received = 0;
        m_total = -1;
        m_resumes = 0;
        const quint64 request = ++m_request;
        m_resolver->resolve(id).then(this, [this, request, id](const Result<StreamManifest> &manifest) {
            if (request != m_request || m_current != id) {
                return; // no longer wanted, or the network was reset meanwhile
            }
            const auto stream = manifest ? manifest->pick(StreamManifest::Quality::High) : std::nullopt;
            if (!stream) {
                giveUp(id);
                return;
            }
            download(id, stream->url);
        });
    }
}

void OfflineAudio::download(const QString &videoId, const QUrl &url)
{
    m_url = url;
    if (!m_file) {
        m_file = new QFile(partialPath(videoId), this);
        if (!m_file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            giveUp(videoId);
            return;
        }
    }
    // Carry on right after what was saved: a write that failed may have left
    // part of a chunk behind it.
    if ((m_file->size() != m_received && !m_file->resize(m_received)) || (m_file->pos() != m_received && !m_file->seek(m_received))) {
        giveUp(videoId);
        return;
    }
    QNetworkRequest request(url);
    request.setTransferTimeout(StallTimeoutMs);
    // Also YouTube's way to serve at full speed (see PlayerResponse.cpp).
    request.setRawHeader("Range", "bytes=" + QByteArray::number(m_received) + '-');
    request.setRawHeader("Accept-Encoding", "identity");
    m_reply = m_network->get(request);
    connect(m_reply, &QNetworkReply::metaDataChanged, this, [this] {
        const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 206) {
            static const QRegularExpression pattern(u"^bytes (\\d+)-\\d+/(\\d+)$"_s);
            const auto match = pattern.match(QString::fromLatin1(m_reply->rawHeader("Content-Range")));
            const qint64 total = match.hasMatch() ? match.captured(2).toLongLong() : -1;
            // Not the continuation of what we have: start over.
            if (!match.hasMatch() || match.captured(1).toLongLong() != m_received || (m_total >= 0 && total != m_total)) {
                restart();
                return;
            }
            m_total = total;
        } else if (status == 200) {
            if (m_received > 0) {
                restart(); // the server ignored the range
                return;
            }
            const qint64 total = m_reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
            m_total = total > 0 ? total : -1;
        }
        if (m_total > 0 && !hasRoomFor(m_total - m_received)) {
            stop(); // next() waits for room
        }
    });
    connect(m_reply, &QNetworkReply::readyRead, this, &OfflineAudio::receive);
    connect(m_reply, &QNetworkReply::finished, this, &OfflineAudio::finished);
}

void OfflineAudio::restart()
{
    m_file->resize(0);
    m_file->seek(0);
    m_received = 0;
    m_total = -1;
    m_reply->abort(); // finished() resumes, from 0 now
}

void OfflineAudio::receive()
{
    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status != 200 && status != 206) {
        return; // an error page
    }
    const QByteArray data = m_reply->readAll();
    if (data.isEmpty()) {
        return;
    }
    // QFile buffers: a write "succeeds" on a full disk, and only the flush
    // tells. Counting bytes that never reached the file made truncated files
    // pass for complete ones.
    if (m_file->write(data) != data.size() || !m_file->flush()) {
        const QString id = m_current;
        stop();
        if (hasRoomFor(0)) {
            giveUp(id); // not the disk: tried again later
        }
        return; // otherwise next() waits for room
    }
    m_received += data.size();
    m_resumes = 0;
}

void OfflineAudio::finished()
{
    receive(); // what is left
    if (!m_reply) {
        return; // receive() could not write it, and stopped
    }
    QNetworkReply *reply = std::exchange(m_reply, nullptr);
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool ok = reply->error() == QNetworkReply::NoError && (status == 200 || status == 206);
    const QString id = m_current;

    if (ok && m_received > 0 && (m_total < 0 || m_received == m_total)) {
        const bool written = m_file->flush() && m_file->size() == m_received;
        m_file->close();
        delete std::exchange(m_file, nullptr);
        const bool saved = written && QFileInfo(partialPath(id)).size() == m_received && keep(id);
        m_current.clear();
        if (!saved) {
            QFile::remove(partialPath(id));
            giveUp(id);
            return;
        }
        Q_EMIT changed();
        next();
        return;
    }

    // Cut short (network, timeout): carry on from where it stopped.
    const bool httpError = status >= 400;
    if (!httpError && m_resumes < MaxResumes) {
        ++m_resumes;
        m_resume.start();
        return;
    }
    giveUp(id);
}

void OfflineAudio::giveUp(const QString &videoId)
{
    stop();
    // The URL may have expired or been refused: resolve afresh next time.
    m_resolver->invalidate(videoId);
    m_failed.insert(videoId);
    if (!m_retry.isActive()) {
        m_retry.start();
    }
    next();
}

void OfflineAudio::stop()
{
    ++m_request;
    m_resume.stop();
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (m_file) {
        m_file->close();
        m_file->remove();
        delete std::exchange(m_file, nullptr);
    }
    if (!m_current.isEmpty()) {
        QFile::remove(partialPath(m_current));
    }
    m_current.clear();
    m_received = 0;
    m_total = -1;
}

} // namespace DarkMusic
