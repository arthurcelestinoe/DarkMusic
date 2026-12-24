// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QPalette>

namespace DarkMusic::Platform
{

//! Turns a QPalette into a KDE color scheme (.colors file contents).
//! Kirigami and the KDE Quick Controls styles take their colors from KColorScheme,
//! not from QPalette, so this is how a system palette reaches them.
QByteArray colorSchemeFromPalette(const QPalette &palette);

//! True when the palette's window color is dark.
bool isDark(const QPalette &palette);

} // namespace DarkMusic::Platform
