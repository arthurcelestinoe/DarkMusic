// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "AudioCache.h"

#include <QDateTime>
#include <QFile>
#include <QRegularExpression>
#include <QStorageInfo>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace DarkMusic
{

static constexpr qint64 MinFreeBytes = 200LL * 1024 * 1024;
// More than AudioProxy keeps downloads for: older ones cannot complete anymore.
static constexpr qsizetype MaxPlayedWhileDownloading = 16;

// Ids come from the network and become file names.
static bool isSafe(const QString &videoId)
{
    static const QRegularExpression pattern(u"\\A[A-Za-z0-9_-]{1,64}\\z"_s);
    return pattern.match(videoId).hasMatch();
}

AudioCache::AudioCache(const QString &directory, int limit, QObject *parent)
    : QObject(parent)
    , m_dir(directory)
    , m_limit(std::max(0, limit))
{
    m_dir.mkpath(u"."_s);
    // Downloads that a previous run did not finish.
    for (const QString &name : m_dir.entryList({u"*.part"_s}, QDir::Files)) {
        m_dir.remove(name);
    }
    prune();
}

void AudioCache::setLimit(int limit)
{
    m_limit = std::max(0, limit);
    prune();
}

QString AudioCache::path(const QString &videoId) const
{
    return m_dir.absoluteFilePath(videoId + u".audio"_s);
}

QString AudioCache::partialPath(const QString &videoId) const
{
    return m_dir.absoluteFilePath(videoId + u".part"_s);
}

std::optional<QString> AudioCache::find(const QString &videoId) const
{
    if (!isSafe(videoId) || !QFile::exists(path(videoId))) {
        return std::nullopt;
    }
    return path(videoId);
}

void AudioCache::remove(const QString &videoId)
{
    m_playedWhileDownloading.removeAll(videoId);
    if (isSafe(videoId)) {
        QFile::remove(path(videoId));
    }
}

bool AudioCache::accepts(const QString &videoId) const
{
    if (m_limit == 0 || !isSafe(videoId) || !m_dir.exists()) {
        return false;
    }
    const QStorageInfo disk(m_dir);
    return !disk.isValid() || disk.bytesAvailable() > MinFreeBytes;
}

void AudioCache::notePlayed(const QString &videoId)
{
    if (find(videoId)) {
        stamp(videoId, QDateTime::currentDateTimeUtc());
        prune();
    } else {
        m_playedWhileDownloading.removeAll(videoId);
        m_playedWhileDownloading.append(videoId);
        if (m_playedWhileDownloading.size() > MaxPlayedWhileDownloading) {
            m_playedWhileDownloading.removeFirst();
        }
    }
}

void AudioCache::noteAdded(const QString &videoId)
{
    if (m_playedWhileDownloading.removeAll(videoId) > 0) {
        stamp(videoId, QDateTime::currentDateTimeUtc());
        prune();
    } else {
        // No prune here: it would take this one, which is about to play.
        stamp(videoId, QDateTime::fromSecsSinceEpoch(1));
    }
}

void AudioCache::stamp(const QString &videoId, const QDateTime &time)
{
    QFile file(path(videoId));
    if (file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)) {
        file.setFileTime(time, QFileDevice::FileModificationTime);
    }
}

void AudioCache::prune()
{
    // Newest first.
    const QStringList names = m_dir.entryList({u"*.audio"_s}, QDir::Files, QDir::Time);
    for (const QString &name : names.mid(m_limit)) {
        m_dir.remove(name);
    }
}

} // namespace DarkMusic
