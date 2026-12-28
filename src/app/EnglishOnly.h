// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QTranslator>

//! Until DarkMusic is translated: everything in English, the strings of
//! Kirigami and KDE Frameworks too. Those come translated, and next to ours
//! they made a page of two languages (an About page in Portuguese, say).
//!
//! It answers every string with itself. Qt asks the translator installed last
//! first, and libraries install theirs as they load (ECM's QM loader), so it
//! goes back to the top whenever another one comes in.
class EnglishOnly : public QTranslator
{
    Q_OBJECT
public:
    explicit EnglishOnly(QObject *parent = nullptr);
    ~EnglishOnly() override;

    QString translate(const char *context, const char *sourceText, const char *disambiguation, int n) const override;
    bool isEmpty() const override { return false; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void installOnTop();

    bool m_installing = false;
};
