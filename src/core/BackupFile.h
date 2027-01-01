// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Backup.h"
#include "Error.h"

#include <QByteArray>

//! A LibraryBackup as a file, in JSON. Like a playlist file it may come from
//! anyone: every value is checked, and what cannot be trusted is left out.
namespace DarkMusic::BackupFile
{

constexpr int Version = 1;
constexpr qint64 MaxBytes = 128 * 1024 * 1024;
constexpr int MaxPlaylists = 2'000;
constexpr int MaxPlays = 100'000;
constexpr int MaxSettings = 100;

//! `appVersion`: of the DarkMusic that made it, for whoever reads the file.
QByteArray write(const LibraryBackup &backup, const QString &appVersion);

struct Read {
    LibraryBackup backup;
    //! Songs, playlists or plays left out.
    int skipped = 0;
    QDateTime createdAt; //!< invalid if the file does not say
};
//! Fails with Unsupported for a newer version, Parse for anything else.
Result<Read> read(const QByteArray &data);

} // namespace DarkMusic::BackupFile
