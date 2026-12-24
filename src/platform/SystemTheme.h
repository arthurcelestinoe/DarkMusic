// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QPalette>

#include <functional>
#include <optional>

namespace DarkMusic::Platform
{

//! Makes the app follow the system's colors (light/dark and accent) outside
//! Plasma, where Kirigami would otherwise fall back to the stock Breeze light.
//!  - Linux: the palette of the Qt platform theme (qt6ct, GTK, portal...).
//!  - Android: Material You colors from the wallpaper, light or dark per system.
//! On Plasma it does nothing: kdeglobals already is the system theme there.
class SystemTheme : public QObject
{
    Q_OBJECT
public:
    explicit SystemTheme(QObject *parent = nullptr);

    //! Applies the current system colors. Call before loading QML.
    void apply();

private:
    std::optional<QPalette> systemPalette();
    QString m_schemePath;
    int m_generation = 0;
};

#ifdef Q_OS_ANDROID
//! Material You palette (Android 12+); nullopt on older versions.
std::optional<QPalette> materialYouPalette(bool dark);
#else
//! The accent color the XDG desktop portal reports, if any.
std::optional<QColor> portalAccentColor();
//! Calls `callback` whenever the portal's appearance settings change.
void watchPortalAppearance(QObject *context, std::function<void()> callback);
#endif

//! Readable text color on top of `background`.
QColor contrastingText(const QColor &background);

} // namespace DarkMusic::Platform
