// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SystemTheme.h"

#include "ColorSchemeWriter.h"

#include <KColorScheme>
#include <KSharedConfig>

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QStandardPaths>
#include <QStyleHints>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcTheme, "darkmusic.platform.theme")

namespace DarkMusic::Platform
{

namespace
{
bool onPlasma()
{
    return qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(u"KDE"_s, Qt::CaseInsensitive);
}

//! qt6ct/qt5ct mean the user picked a Qt palette on purpose: take it as is.
bool paletteChosenByUser()
{
    return qEnvironmentVariable("QT_QPA_PLATFORMTHEME").contains(u"ct"_s);
}
}

QColor contrastingText(const QColor &background)
{
    // Relative luminance (sRGB approximation) against a mid threshold.
    const double l = 0.2126 * background.redF() + 0.7152 * background.greenF() + 0.0722 * background.blueF();
    return l > 0.5 ? QColor(0x10, 0x10, 0x10) : QColor(0xfc, 0xfc, 0xfc);
}

SystemTheme::SystemTheme(QObject *parent)
    : QObject(parent)
{
    if (onPlasma()) {
        return;
    }
    // Leftovers of the previous run.
    QDir cache(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    for (const QString &name : cache.entryList({u"system-*.colors"_s}, QDir::Files)) {
        cache.remove(name);
    }
    // Queued: KColorSchemeManager also reacts to this signal and resets the
    // scheme to its own default; we must apply ours after it.
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &SystemTheme::apply, Qt::QueuedConnection);
#ifndef Q_OS_ANDROID
    if (!paletteChosenByUser()) {
        watchPortalAppearance(this, [this] {
            apply();
        });
    }
#endif
}

std::optional<QPalette> SystemTheme::systemPalette()
{
#ifdef Q_OS_ANDROID
    return materialYouPalette(QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark);
#else
    // Drop our own palette first so that we read the platform theme's.
    if (m_generation > 0) {
        QGuiApplication::setPalette(QPalette());
    }
    QPalette palette = QGuiApplication::palette();

    // Qt's own themes ignore the desktop's accent color: take it from the portal.
    if (!paletteChosenByUser()) {
        if (const auto accent = portalAccentColor()) {
            const QColor onAccent = contrastingText(*accent);
            for (const auto group : {QPalette::Active, QPalette::Inactive}) {
                palette.setColor(group, QPalette::Highlight, *accent);
                palette.setColor(group, QPalette::Accent, *accent);
                palette.setColor(group, QPalette::HighlightedText, onAccent);
                palette.setColor(group, QPalette::Link, *accent);
            }
        }
    }
    return palette;
#endif
}

void SystemTheme::apply()
{
    if (onPlasma()) {
        return;
    }
    const auto palette = systemPalette();
    if (!palette) {
        return; // keep Kirigami's defaults
    }

    // A new file name each time: KSharedConfig caches by path.
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    const QString path = dir + u"/system-%1.colors"_s.arg(++m_generation);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qCWarning(lcTheme) << "cannot write" << path << file.errorString();
        return;
    }
    file.write(colorSchemeFromPalette(*palette));
    file.close();

    // Older files stay until the next start: Kirigami may still hold them.
    m_schemePath = path;

    // KColorScheme (and through it Kirigami) reads this property; the palette
    // keeps plain Qt Quick and widget-style drawing in step.
    qApp->setProperty("KDE_COLOR_SCHEME_PATH", path);
    QGuiApplication::setPalette(KColorScheme::createApplicationPalette(KSharedConfig::openConfig(path, KConfig::SimpleConfig)));
    qCDebug(lcTheme) << "applied system colors, dark:" << isDark(*palette) << "window" << palette->color(QPalette::Window).name()
                     << "highlight" << palette->color(QPalette::Highlight).name() << "accent" << palette->color(QPalette::Accent).name();
}

} // namespace DarkMusic::Platform
