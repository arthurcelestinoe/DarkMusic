// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "FilePicker.h"

#ifndef Q_OS_ANDROID
#include <QDir>
#include <QFileInfo>
#include <QFileDialog>
#include <QStandardPaths>
#endif

namespace
{
#ifndef Q_OS_ANDROID
void pick(QFileDialog::AcceptMode mode, const QString &title, const QString &fileName, const QString &filter, QJSValue onPicked)
{
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    auto *dialog = new QFileDialog(nullptr, title, QDir(documents).filePath(fileName), filter);
    dialog->setAcceptMode(mode);
    dialog->setFileMode(mode == QFileDialog::AcceptSave ? QFileDialog::AnyFile : QFileDialog::ExistingFile);
    if (mode == QFileDialog::AcceptSave) {
        dialog->setDefaultSuffix(QFileInfo(fileName).suffix());
    }
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::ApplicationModal);
    QObject::connect(dialog, &QFileDialog::urlSelected, dialog, [onPicked](const QUrl &url) mutable {
        onPicked.call({QJSValue(url.toString())});
    });
    dialog->open();
}
#endif
}

bool FilePicker::available()
{
#ifdef Q_OS_ANDROID
    return false;
#else
    return true;
#endif
}

void FilePicker::save(const QString &title, const QString &fileName, const QString &filter, const QJSValue &onPicked)
{
#ifndef Q_OS_ANDROID
    pick(QFileDialog::AcceptSave, title, fileName, filter, onPicked);
#else
    Q_UNUSED(title) Q_UNUSED(fileName) Q_UNUSED(filter) Q_UNUSED(onPicked)
#endif
}

void FilePicker::open(const QString &title, const QString &filter, const QJSValue &onPicked)
{
#ifndef Q_OS_ANDROID
    pick(QFileDialog::AcceptOpen, title, QString(), filter, onPicked);
#else
    Q_UNUSED(title) Q_UNUSED(filter) Q_UNUSED(onPicked)
#endif
}
