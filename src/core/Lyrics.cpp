// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Lyrics.h"

#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace DarkMusic
{

namespace
{
// Lyrics are written by anyone (LRCLIB takes them without an account). A song
// repeats a line at a few times, a chorus perhaps a dozen; these bounds are far
// past any song, and keep a made-up text from taking all the memory, or the
// time: a line with more times than this is not read further.
constexpr int MaxTimesPerLine = 100;
constexpr qsizetype MaxLines = 10'000;
}

QList<LyricLine> parseLrc(QStringView lrc)
{
    // [mm:ss], [mm:ss.x], [mm:ss.xx] or [mm:ss.xxx]; also ':' before the
    // fraction. Minutes are bounded so that the milliseconds cannot overflow.
    static const QRegularExpression tag(u"^\\[(\\d{1,5}):(\\d{1,2})(?:[.:](\\d{1,3}))?\\]"_s);
    QList<LyricLine> lines;
    for (QStringView line : lrc.tokenize(u'\n')) {
        line = line.trimmed();
        QList<qint64> times;
        for (auto match = tag.matchView(line); match.hasMatch(); match = tag.matchView(line)) {
            const QStringView fraction = match.capturedView(3);
            qint64 ms = (match.capturedView(1).toLongLong() * 60 + match.capturedView(2).toLongLong()) * 1000;
            if (!fraction.isEmpty()) {
                // ".5" is half a second, ".05" a twentieth.
                ms += fraction.toLongLong() * (fraction.size() == 1 ? 100 : fraction.size() == 2 ? 10 : 1);
            }
            if (times.size() == MaxTimesPerLine) {
                times.clear(); // not a line of a song
                break;
            }
            times.append(ms);
            line = line.sliced(match.capturedLength()).trimmed();
        }
        const QString text = line.toString(); // shared by every time of the line
        for (const qint64 ms : std::as_const(times)) {
            if (lines.size() == MaxLines) {
                break;
            }
            lines.append({ms, text});
        }
    }
    std::ranges::stable_sort(lines, {}, &LyricLine::timeMs);
    return lines;
}

qsizetype lineAt(const QList<LyricLine> &lines, qint64 positionMs)
{
    const auto next = std::ranges::upper_bound(lines, positionMs, {}, &LyricLine::timeMs);
    return (next - lines.cbegin()) - 1;
}

FallbackLyricsProvider::FallbackLyricsProvider(LyricsProvider *first, LyricsProvider *second, QObject *parent)
    : QObject(parent)
    , m_first(first)
    , m_second(second)
{
}

QFuture<Result<Lyrics>> FallbackLyricsProvider::lyrics(const Track &track)
{
    return m_first->lyrics(track)
        .then(this,
              [this, track](const Result<Lyrics> &found) -> QFuture<Result<Lyrics>> {
                  // Instrumental: nothing to look further for.
                  if (found && (!found->isEmpty() || found->instrumental)) {
                      return QtFuture::makeReadyValueFuture(found);
                  }
                  return m_second->lyrics(track).then(this, [found](const Result<Lyrics> &other) -> Result<Lyrics> {
                      return !other && found ? found : other; // none rather than an error
                  });
              })
        .unwrap();
}

} // namespace DarkMusic
