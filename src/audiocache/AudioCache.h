// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDir>
#include <QObject>
#include <QStringList>

#include <optional>

namespace DarkMusic
{

//! The audio files of the last played tracks. The directory is the only record:
//! a file's modification time says when its track was last played, so nothing
//! gets out of step when the system clears the cache.
class AudioCache : public QObject
{
    Q_OBJECT
public:
    static constexpr int DefaultLimit = 20;

    explicit AudioCache(const QString &directory, int limit = DefaultLimit, QObject *parent = nullptr);

    //! How many tracks to keep; 0 turns the cache off and empties it.
    int limit() const { return m_limit; }
    void setLimit(int limit);

    //! The complete audio of a track, if it is here.
    std::optional<QString> find(const QString &videoId) const;
    void remove(const QString &videoId);

    //! Whether this track can be added: the cache is on and the disk has room.
    bool accepts(const QString &videoId) const;
    //! Where the audio goes once complete, and while it is being downloaded.
    QString path(const QString &videoId) const;
    QString partialPath(const QString &videoId) const;

    //! The track started playing: it is the last one to go now.
    void notePlayed(const QString &videoId);
    //! The file at path() is complete. Tracks that were only preloaded are the
    //! first to go, so that they do not push out one that was played.
    void noteAdded(const QString &videoId);

private:
    void stamp(const QString &videoId, const QDateTime &time);
    void prune();

    QDir m_dir;
    int m_limit;
    //! Newest last. Bounded: a skipped track's download never completes.
    QStringList m_playedWhileDownloading;
};

} // namespace DarkMusic
