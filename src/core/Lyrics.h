// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Error.h"
#include "Track.h"

#include <QFuture>
#include <QList>
#include <QObject>
#include <QString>

namespace DarkMusic
{

//! A line of synced lyrics: shown from `timeMs` until the next line's time.
struct LyricLine {
    qint64 timeMs = 0;
    QString text;

    bool operator==(const LyricLine &) const = default;
};

//! A song's words. Empty (nothing synced, nothing plain) when none were found.
struct Lyrics {
    QList<LyricLine> synced; //!< in time order
    QString plain;
    bool instrumental = false;
    //! Where they come from, to credit it ("LRCLIB", "Source: LyricFind").
    QString source;

    bool isEmpty() const { return synced.isEmpty() && plain.trimmed().isEmpty(); }
};

//! The timed lines of an LRC text ("[01:02.34] words"). Metadata tags
//! ("[ar:...]") are skipped; a line with several times is repeated at each.
QList<LyricLine> parseLrc(QStringView lrc);

//! The line showing at `positionMs`: the last one started; -1 before the first.
qsizetype lineAt(const QList<LyricLine> &lines, qint64 positionMs);

//! Somewhere to find lyrics. A song without any is not an error: an empty Lyrics.
class LyricsProvider
{
public:
    virtual ~LyricsProvider() = default;
    virtual QFuture<Result<Lyrics>> lyrics(const Track &track) = 0;
};

//! Asks `first`, and `second` when the first has none (or fails): the first
//! may know synced lyrics, the second only plain ones but of more songs.
class FallbackLyricsProvider : public QObject, public LyricsProvider
{
    Q_OBJECT
public:
    FallbackLyricsProvider(LyricsProvider *first, LyricsProvider *second, QObject *parent = nullptr);

    QFuture<Result<Lyrics>> lyrics(const Track &track) override;

private:
    LyricsProvider *m_first;
    LyricsProvider *m_second;
};

} // namespace DarkMusic
