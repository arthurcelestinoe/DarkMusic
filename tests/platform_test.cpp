// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// The generated color scheme must read back, through KColorScheme, as the
// palette it came from: that is what Kirigami will see.

#include "platform/ColorSchemeWriter.h"
#include "platform/MprisMediaControls.h"

#include <KColorScheme>
#include <KSharedConfig>

#include <QDBusObjectPath>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QUrl>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace DarkMusic::Platform;

class PlatformTest : public QObject
{
    Q_OBJECT

    static QPalette darkPalette()
    {
        QPalette p;
        p.setColor(QPalette::Window, QColor(0x13, 0x0d, 0x0b));
        p.setColor(QPalette::WindowText, QColor(0xf5, 0xe5, 0xe2));
        p.setColor(QPalette::Base, QColor(0x19, 0x11, 0x10));
        p.setColor(QPalette::AlternateBase, QColor(0x20, 0x17, 0x16));
        p.setColor(QPalette::Text, QColor(0xf5, 0xe5, 0xe2));
        p.setColor(QPalette::Button, QColor(0x2e, 0x23, 0x22));
        p.setColor(QPalette::ButtonText, QColor(0xf5, 0xe5, 0xe2));
        p.setColor(QPalette::Highlight, QColor(0xfd, 0x9c, 0x8e));
        p.setColor(QPalette::HighlightedText, QColor(0x5f, 0x20, 0x17));
        return p;
    }

private Q_SLOTS:
    void roundTripsThroughKColorScheme()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"t.colors"_s);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(colorSchemeFromPalette(darkPalette()));
        file.close();

        const auto config = KSharedConfig::openConfig(path, KConfig::SimpleConfig);
        const KColorScheme window(QPalette::Active, KColorScheme::Window, config);
        const KColorScheme view(QPalette::Active, KColorScheme::View, config);
        const KColorScheme selection(QPalette::Active, KColorScheme::Selection, config);

        QCOMPARE(window.background().color(), QColor(0x13, 0x0d, 0x0b));
        QCOMPARE(window.foreground().color(), QColor(0xf5, 0xe5, 0xe2));
        QCOMPARE(view.background().color(), QColor(0x19, 0x11, 0x10));
        QCOMPARE(selection.background().color(), QColor(0xfd, 0x9c, 0x8e));
        QCOMPARE(selection.foreground().color(), QColor(0x5f, 0x20, 0x17));
        // The accent drives focus and links.
        QCOMPARE(window.decoration(KColorScheme::FocusColor).color(), QColor(0xfd, 0x9c, 0x8e));
        QCOMPARE(view.foreground(KColorScheme::LinkText).color(), QColor(0xfd, 0x9c, 0x8e));

        const QPalette app = KColorScheme::createApplicationPalette(config);
        QCOMPARE(app.color(QPalette::Window), QColor(0x13, 0x0d, 0x0b));
        QCOMPARE(app.color(QPalette::Highlight), QColor(0xfd, 0x9c, 0x8e));
    }

    void mprisShowsTheSong()
    {
        QStandardPaths::setTestModeEnabled(true);
        using DarkMusic::MediaControls;
        DarkMusic::Platform::MprisMediaControls mpris(u"io.github.arthurcelestinoe.DarkMusic"_s);
        QCOMPARE(mpris.playbackStatus(), u"Stopped"_s);
        QCOMPARE(mpris.trackId(), u"/org/mpris/MediaPlayer2/TrackList/NoTrack"_s);
        QCOMPARE(mpris.metadata().size(), 1);

        QSignalSpy seeked(&mpris, &DarkMusic::Platform::MprisMediaControls::seeked);
        MediaControls::State state{.videoId = u"dQw4w9W-cQ"_s,
                                   .title = u"Song"_s,
                                   .artist = u"Artist"_s,
                                   .album = {},
                                   .status = MediaControls::Status::Loading,
                                   .duration = 200'000,
                                   .lyrics = u"[00:01.00] words"_s};
        mpris.update(state);
        QCOMPARE(mpris.playbackStatus(), u"Playing"_s);
        // Object paths take no "-".
        QVERIFY(QDBusObjectPath(mpris.trackId()).path() == mpris.trackId());
        QVERIFY(!mpris.trackId().contains(u'-'));
        const QVariantMap metadata = mpris.metadata();
        QCOMPARE(metadata.value(u"xesam:title"_s).toString(), u"Song"_s);
        QCOMPARE(metadata.value(u"xesam:artist"_s).toStringList(), QStringList{u"Artist"_s});
        QCOMPARE(metadata.value(u"mpris:length"_s).toLongLong(), 200'000'000);
        QCOMPARE(metadata.value(u"xesam:asText"_s).toString(), u"[00:01.00] words"_s);
        QVERIFY(!metadata.contains(u"xesam:album"_s));
        QVERIFY(!metadata.contains(u"mpris:artUrl"_s));

        // Playing on is no seek; a jump is.
        state.status = MediaControls::Status::Playing;
        state.position = 0;
        mpris.update(state);
        state.position = 500;
        mpris.update(state);
        QCOMPARE(seeked.count(), 0);
        state.position = 90'000;
        mpris.update(state);
        QCOMPARE(seeked.count(), 1);
        QVERIFY(seeked.first().first().toLongLong() >= 90'000'000);

        // The cover, as a file of its own for each.
        const QByteArray png = QByteArray::fromBase64(
            "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg==");
        mpris.setCover(png);
        const QUrl first(mpris.metadata().value(u"mpris:artUrl"_s).toString());
        QVERIFY(first.isLocalFile());
        QVERIFY(first.toLocalFile().endsWith(u".png"_s));
        QFile file(first.toLocalFile());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), png);
        mpris.setCover(png);
        const QUrl second(mpris.metadata().value(u"mpris:artUrl"_s).toString());
        QVERIFY(second != first);
        QVERIFY(!QFile::exists(first.toLocalFile()));
        mpris.setCover({});
        QVERIFY(!mpris.metadata().contains(u"mpris:artUrl"_s));
        QVERIFY(!QFile::exists(second.toLocalFile()));
    }

    void darkness()
    {
        QVERIFY(isDark(darkPalette()));
        QPalette light;
        light.setColor(QPalette::Window, QColor(0xf5, 0xf5, 0xf5));
        QVERIFY(!isDark(light));
    }
};

QTEST_GUILESS_MAIN(PlatformTest)
#include "platform_test.moc"
