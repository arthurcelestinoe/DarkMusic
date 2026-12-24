// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ColorSchemeWriter.h"

#include <QColor>
#include <QStringList>

namespace DarkMusic::Platform
{

namespace
{

QColor mix(const QColor &a, const QColor &b, double amount)
{
    const auto lerp = [amount](double x, double y) {
        return x + (y - x) * amount;
    };
    return QColor::fromRgbF(float(lerp(a.redF(), b.redF())), float(lerp(a.greenF(), b.greenF())), float(lerp(a.blueF(), b.blueF())));
}

QByteArray rgb(const QColor &c)
{
    return QByteArray::number(c.red()) + ',' + QByteArray::number(c.green()) + ',' + QByteArray::number(c.blue());
}

struct ColorSet {
    QColor background;
    QColor alternate;
    QColor foreground;
};

} // namespace

bool isDark(const QPalette &palette)
{
    return palette.color(QPalette::Window).lightnessF() < 0.5;
}

QByteArray colorSchemeFromPalette(const QPalette &p)
{
    const bool dark = isDark(p);
    const QColor window = p.color(QPalette::Window);
    const QColor text = p.color(QPalette::WindowText);
    const QColor accent = p.color(QPalette::Highlight);

    // Status colors stay recognisable; only their lightness follows the theme.
    const QColor negative = dark ? QColor(0xed, 0x15, 0x15) : QColor(0xda, 0x44, 0x53);
    const QColor neutral = dark ? QColor(0xf6, 0x74, 0x00) : QColor(0xf6, 0x74, 0x00);
    const QColor positive = dark ? QColor(0x27, 0xae, 0x60) : QColor(0x27, 0xae, 0x60);

    const QList<std::pair<const char *, ColorSet>> sets = {
        {"Window", {window, mix(window, text, 0.04), text}},
        {"View", {p.color(QPalette::Base), p.color(QPalette::AlternateBase), p.color(QPalette::Text)}},
        {"Button", {p.color(QPalette::Button), mix(p.color(QPalette::Button), text, 0.06), p.color(QPalette::ButtonText)}},
        {"Selection", {accent, mix(accent, window, 0.3), p.color(QPalette::HighlightedText)}},
        {"Tooltip", {p.color(QPalette::ToolTipBase), mix(p.color(QPalette::ToolTipBase), text, 0.04), p.color(QPalette::ToolTipText)}},
        {"Header", {mix(window, text, 0.06), mix(window, text, 0.09), text}},
        {"Complementary", {mix(window, QColor(Qt::black), 0.3), window, text}},
    };

    QByteArray out = "[General]\nColorScheme=DarkMusicSystem\nName=System\n\n";
    for (const auto &[name, set] : sets) {
        const QColor inactive = mix(set.foreground, set.background, 0.4);
        out += "[Colors:" + QByteArray(name) + "]\n";
        out += "BackgroundNormal=" + rgb(set.background) + '\n';
        out += "BackgroundAlternate=" + rgb(set.alternate) + '\n';
        out += "ForegroundNormal=" + rgb(set.foreground) + '\n';
        out += "ForegroundInactive=" + rgb(inactive) + '\n';
        // On the selection itself the accent would be invisible.
        const QColor active = std::string_view(name) == "Selection" ? set.foreground : accent;
        out += "ForegroundActive=" + rgb(active) + '\n';
        out += "ForegroundLink=" + rgb(active) + '\n';
        out += "ForegroundVisited=" + rgb(mix(active, set.foreground, 0.4)) + '\n';
        out += "ForegroundNegative=" + rgb(negative) + '\n';
        out += "ForegroundNeutral=" + rgb(neutral) + '\n';
        out += "ForegroundPositive=" + rgb(positive) + '\n';
        out += "DecorationFocus=" + rgb(accent) + '\n';
        out += "DecorationHover=" + rgb(accent) + "\n\n";
    }
    return out;
}

} // namespace DarkMusic::Platform
