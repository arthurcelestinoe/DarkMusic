// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

// Material You (dynamic color) palette from the Android system, API 31+.

#include "SystemTheme.h"

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>

namespace DarkMusic::Platform
{

namespace
{

QColor systemColor(const QJniObject &context, const char *name)
{
    const jint id = QJniObject::getStaticField<jint>("android/R$color", name);
    const jint argb = context.callMethod<jint>("getColor", "(I)I", id);
    QJniEnvironment env;
    if (env.checkAndClearExceptions()) {
        return {};
    }
    return QColor::fromRgba(uint(argb));
}

} // namespace

std::optional<QPalette> materialYouPalette(bool dark)
{
    if (QNativeInterface::QAndroidApplication::sdkVersion() < 31) {
        return std::nullopt;
    }
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    const auto c = [&context](const char *name) {
        return systemColor(context, name);
    };

    // Roughly Material 3's roles: surface, surface container, on-surface, primary...
    QPalette p;
    QColor window, base, alternate, button, text, placeholder, accent, onAccent, tooltip, tooltipText;
    if (dark) {
        window = c("system_neutral1_900");
        base = c("system_neutral1_900");
        alternate = c("system_neutral1_800");
        button = c("system_neutral2_800");
        text = c("system_neutral1_100");
        placeholder = c("system_neutral2_400");
        accent = c("system_accent1_200");
        onAccent = c("system_accent1_800");
        tooltip = c("system_neutral1_100");
        tooltipText = c("system_neutral1_900");
    } else {
        window = c("system_neutral1_50");
        base = c("system_neutral1_10");
        alternate = c("system_neutral1_50");
        button = c("system_neutral2_100");
        text = c("system_neutral1_900");
        placeholder = c("system_neutral2_500");
        accent = c("system_accent1_600");
        onAccent = c("system_accent1_0");
        tooltip = c("system_neutral1_800");
        tooltipText = c("system_neutral1_50");
    }
    if (!window.isValid() || !accent.isValid()) {
        return std::nullopt;
    }

    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, alternate);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::PlaceholderText, placeholder);
    p.setColor(QPalette::Button, button);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::Accent, accent);
    p.setColor(QPalette::HighlightedText, onAccent);
    p.setColor(QPalette::Link, accent);
    p.setColor(QPalette::ToolTipBase, tooltip);
    p.setColor(QPalette::ToolTipText, tooltipText);
    return p;
}

} // namespace DarkMusic::Platform
