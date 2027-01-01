// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Settings.h"
#include "core/Backup.h"
#include "core/Library.h"

#include <QObject>
#include <QUrl>
#include <QtQmlIntegration>

#include <optional>

//! The backup of everything the user has, without the audio: to a file, and
//! back. Restoring goes in two steps, so that the user sees what a file holds
//! before choosing to replace or merge: inspect(), then restore().
class BackupManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App.backup")

public:
    BackupManager(DarkMusic::Library *library, Settings *settings, QObject *parent = nullptr);

    //! A name for the file: the app's and today's date.
    Q_INVOKABLE QString fileName() const;
    //! saved() or saveFailed().
    Q_INVOKABLE void save(const QUrl &file);
    //! Reads a backup: inspected(), which says what it holds, or inspectFailed().
    Q_INVOKABLE void inspect(const QUrl &file);
    //! Restores the backup inspect() read: restored() or restoreFailed().
    Q_INVOKABLE void restore(bool merge);
    //! Forgets the backup inspect() read, the user having chosen not to restore it.
    Q_INVOKABLE void cancel();

Q_SIGNALS:
    void saved();
    void saveFailed();
    //! `createdAt` is empty if the file does not say; `skipped` songs,
    //! playlists or plays could not be read.
    void inspected(int playlists, int favorites, int plays, const QString &createdAt, int skipped);
    //! `newer`: made by a newer DarkMusic.
    void inspectFailed(bool newer);
    void restored();
    void restoreFailed();

private:
    DarkMusic::Library *m_library;
    Settings *m_settings;
    std::optional<DarkMusic::LibraryBackup> m_pending;
};
