// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// LRCLIB responses, from saved copies of real ones.

#include "providers/lrclib/LrcLibParser.h"

#include <QFile>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace DarkMusic;
using namespace DarkMusic::LrcLib;

namespace
{
QByteArray fixture(const char *name)
{
    QFile file(QFINDTESTDATA(u"data/"_s + QLatin1StringView(name)));
    if (!file.open(QIODevice::ReadOnly)) {
        qFatal("missing fixture %s", name);
    }
    return file.readAll();
}
}

class LrcLibTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void readsARecord()
    {
        const auto lyrics = parseRecord(R"({"trackName":"A Song","duration":248.0,"instrumental":false,
            "plainLyrics":"First line of the song\nSecond line",
            "syncedLyrics":"[00:30.64] First line of the song\n[00:35.11] Second line"})");
        QVERIFY(lyrics.has_value());
        QCOMPARE(lyrics->synced.size(), 2);
        QCOMPARE(lyrics->synced[1].timeMs, 35'110);
        QCOMPARE(lyrics->source, u"LRCLIB"_s);

        const auto instrumental = parseRecord(R"({"instrumental":true,"plainLyrics":null,"syncedLyrics":null})");
        QVERIFY(instrumental->instrumental);
        QVERIFY(instrumental->isEmpty());
        QVERIFY(!parseRecord("<html>"));
    }

    void picksTheSameVersion()
    {
        const QByteArray results = fixture("lrclib_search.json");
        // 202 s: the studio version, synced (the live one, 222 s, is not).
        auto lyrics = pickFromSearch(results, 202);
        QVERIFY(lyrics.has_value());
        QVERIFY(!lyrics->synced.isEmpty());
        QCOMPARE(lyrics->synced.first().text, u"First line of the song"_s);
        // 222 s: the live one, which has only plain lyrics.
        lyrics = pickFromSearch(results, 223);
        QVERIFY(lyrics->synced.isEmpty());
        QVERIFY(lyrics->plain.startsWith(u"First line of the song"_s));
        // No version of that length: none, rather than words out of step.
        QVERIFY(pickFromSearch(results, 300)->isEmpty());
        // Length unknown: the first synced.
        QVERIFY(!pickFromSearch(results, 0)->synced.isEmpty());
        QVERIFY(pickFromSearch("[]", 202)->isEmpty());
        QVERIFY(!pickFromSearch("{}", 202));
    }

    void cleansTitles()
    {
        QCOMPARE(cleanTitle(u"Get Lucky (Official Audio) (feat. Pharrell Williams and Nile Rodgers)"_s, u"Daft Punk"_s), u"Get Lucky"_s);
        QCOMPARE(cleanTitle(u"Daft Punk - One More Time [HQ]"_s, u"Daft Punk"_s), u"One More Time"_s);
        QCOMPARE(cleanTitle(u"Quadros (Ao Vivo)"_s, u"Fiduma & Jeca"_s), u"Quadros (Ao Vivo)"_s);
        QCOMPARE(cleanTitle(u"Lose Yourself to Dance (Official Version)"_s, u"Daft Punk"_s), u"Lose Yourself to Dance"_s);
    }
};

QTEST_GUILESS_MAIN(LrcLibTest)
#include "lrclib_test.moc"
