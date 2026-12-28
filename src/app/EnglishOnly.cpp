// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EnglishOnly.h"

#include <QCoreApplication>
#include <QEvent>

#include <utility>

EnglishOnly::EnglishOnly(QObject *parent)
    : QTranslator(parent)
{
    installOnTop();
    QCoreApplication::instance()->installEventFilter(this);
}

EnglishOnly::~EnglishOnly()
{
    QCoreApplication::removeTranslator(this);
}

QString EnglishOnly::translate(const char *, const char *sourceText, const char *, int) const
{
    // Qt replaces %n itself, after the translators.
    return QString::fromUtf8(sourceText);
}

bool EnglishOnly::eventFilter(QObject *watched, QEvent *event)
{
    // Every installTranslator() sends LanguageChange to the application.
    if (event->type() == QEvent::LanguageChange && watched == QCoreApplication::instance() && !m_installing) {
        installOnTop();
    }
    return QTranslator::eventFilter(watched, event);
}

void EnglishOnly::installOnTop()
{
    m_installing = true;
    QCoreApplication::removeTranslator(this);
    QCoreApplication::installTranslator(this);
    m_installing = false;
}
