// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Files.h"

#include <QFile>
#include <QSaveFile>

namespace Files
{

namespace
{
QString pathOf(const QUrl &url)
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}
}

bool write(const QUrl &file, const QByteArray &data)
{
    if (file.isEmpty()) {
        return false;
    }
    if (file.isLocalFile()) {
        QSaveFile out(pathOf(file));
        return out.open(QIODevice::WriteOnly) && out.write(data) == data.size() && out.commit();
    }
    // The document the picker made for it, new and empty: QSaveFile cannot
    // rename over a content:// URL.
    QFile out(pathOf(file));
    const bool ok = out.open(QIODevice::WriteOnly | QIODevice::Truncate) && out.write(data) == data.size();
    out.close();
    return ok && out.error() == QFileDevice::NoError;
}

std::optional<QByteArray> read(const QUrl &file, qint64 max)
{
    QFile in(pathOf(file));
    if (file.isEmpty() || !in.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    QByteArray data = in.read(max + 1);
    if (in.error() != QFileDevice::NoError) {
        return std::nullopt;
    }
    return data;
}

} // namespace Files
