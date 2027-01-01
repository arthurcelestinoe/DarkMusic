// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BackupManager.h"

#include "Files.h"
#include "core/BackupFile.h"

#include <QCoreApplication>
#include <QDate>
#include <QLocale>
#include <QLoggingCategory>

using namespace DarkMusic;
using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcBackup, "darkmusic.backup")

BackupManager::BackupManager(Library *library, Settings *settings, QObject *parent)
    : QObject(parent)
    , m_library(library)
    , m_settings(settings)
{
}

QString BackupManager::fileName() const
{
    return u"DarkMusic backup %1.json"_s.arg(QDate::currentDate().toString(Qt::ISODate));
}

void BackupManager::save(const QUrl &file)
{
    LibraryBackup backup = m_library->backup();
    backup.settings = m_settings->values();
    if (!Files::write(file, BackupFile::write(backup, QCoreApplication::applicationVersion()))) {
        qCWarning(lcBackup) << "cannot write" << file;
        Q_EMIT saveFailed();
        return;
    }
    Q_EMIT saved();
}

void BackupManager::inspect(const QUrl &file)
{
    m_pending.reset();
    const auto data = Files::read(file, BackupFile::MaxBytes);
    if (!data) {
        qCWarning(lcBackup) << "cannot read" << file;
        Q_EMIT inspectFailed(false);
        return;
    }
    auto read = BackupFile::read(*data);
    if (!read) {
        qCWarning(lcBackup) << "cannot restore" << file << read.error().message;
        Q_EMIT inspectFailed(read.error().kind == Error::Kind::Unsupported);
        return;
    }
    m_pending = std::move(read->backup);
    const QString createdAt = read->createdAt.isValid() ? QLocale().toString(read->createdAt.toLocalTime(), QLocale::ShortFormat) : QString();
    Q_EMIT inspected(int(m_pending->playlists.size()), int(m_pending->favorites.size()), int(m_pending->history.size()), createdAt, read->skipped);
}

void BackupManager::restore(bool merge)
{
    if (!m_pending) {
        Q_EMIT restoreFailed();
        return;
    }
    const LibraryBackup backup = *std::exchange(m_pending, std::nullopt);
    if (!m_library->restore(backup, merge ? RestoreMode::Merge : RestoreMode::Replace)) {
        Q_EMIT restoreFailed();
        return;
    }
    // Merging adds to the library; the settings are this device's choices.
    if (!merge) {
        m_settings->apply(backup.settings);
    }
    Q_EMIT restored();
}

void BackupManager::cancel()
{
    m_pending.reset();
}
