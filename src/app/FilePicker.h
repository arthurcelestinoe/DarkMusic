// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QJSValue>
#include <QObject>
#include <QtQmlIntegration>

//! The desktop's own file picker, as QFileDialog gives it: KDE's on Plasma, the
//! portal's where there is one, Qt's widgets (with the system's style) where
//! not. Better than QtQuick.Dialogs there, whose fallback is a dialog of its
//! own in the app's style.
//!
//! Not on Android, which has no QtWidgets: QtQuick.Dialogs' FileDialog opens
//! the system's picker there. `available` tells which to use.
class FilePicker : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    using QObject::QObject;

    static bool available();
    //! Asks where to save, starting in the documents folder with `fileName`.
    //! Calls `onPicked` with the file's URL, unless the user cancels.
    Q_INVOKABLE void save(const QString &title, const QString &fileName, const QString &filter, const QJSValue &onPicked);
    //! Asks for a file to open.
    Q_INVOKABLE void open(const QString &title, const QString &filter, const QJSValue &onPicked);
};
