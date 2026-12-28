// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "OfflineAudio.h"

#include "AudioCache.h"

#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace DarkMusic
{

namespace
{
constexpr int MaxResumes = 5;
constexpr int ResumeDelayMs = 1'000;
constexpr int StallTimeoutMs = 15'000;
// Failures are mostly the network being away: no point in hammering it.
constexpr int RetryDelayMs = 60'000;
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
    m_retry.setSingleShot(true);
    m_retry.setInterval(RetryDelayMs);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        m_failed.clear();
        next();
    });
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
    return true;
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
        for (const QString &candidate : std::as_const(m_wanted)) {
            if (!m_failed.contains(candidate) && !find(candidate)) {
                id = candidate;
                break;
            }
        }
        if (id.isEmpty()) {
            return;
        }

        if (const auto cached = m_cache ? m_cache->find(id) : std::nullopt) {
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
    if (m_file->write(data) != data.size()) {
        m_reply->abort(); // the disk is full: try again later
        return;
    }
    m_received += data.size();
    m_resumes = 0;
}

void OfflineAudio::finished()
{
    receive(); // what is left
    QNetworkReply *reply = std::exchange(m_reply, nullptr);
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool ok = reply->error() == QNetworkReply::NoError && (status == 200 || status == 206);
    const QString id = m_current;

    if (ok && m_received > 0 && (m_total < 0 || m_received == m_total)) {
        m_file->close();
        delete std::exchange(m_file, nullptr);
        const bool saved = keep(id);
        m_current.clear();
        if (!saved) {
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
