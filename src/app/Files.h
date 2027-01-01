// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QUrl>

#include <optional>

//! Files the user picks: a local path, or on Android the content:// URL the
//! system's picker gives, which QFile opens as it is.
namespace Files
{
//! All of `data`, or false. A local file is replaced only once the new one is
//! complete.
bool write(const QUrl &file, const QByteArray &data);
//! At most `max` bytes and one more, for the caller to tell it is too large.
std::optional<QByteArray> read(const QUrl &file, qint64 max);
}
