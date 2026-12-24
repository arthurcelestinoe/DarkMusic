// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// The generated color scheme must read back, through KColorScheme, as the
// palette it came from: that is what Kirigami will see.

#include "platform/ColorSchemeWriter.h"

#include <KColorScheme>
#include <KSharedConfig>

#include <QFile>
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
