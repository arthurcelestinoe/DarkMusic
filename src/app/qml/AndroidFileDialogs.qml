// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtCore
import QtQuick
import QtQuick.Dialogs

// The system's file pickers, on Android: they give content:// URLs, which
// the app reads and writes as they are (see Files.h). The desktop uses
// FilePicker instead. In a file of its own, loaded only on Android, so that
// the desktop packages need no QtQuick.Dialogs.
Item {
    id: dialogs

    // What to do with the file picked.
    property var picked: null

    function save(title, fileName, filter, onPicked) {
        picked = onPicked;
        saveDialog.title = title;
        saveDialog.nameFilters = [filter];
        // Android takes the name of the file to suggest from here.
        saveDialog.selectedFile = saveDialog.currentFolder + "/" + fileName;
        saveDialog.open();
    }
    function open(title, filter, onPicked) {
        picked = onPicked;
        openDialog.title = title;
        openDialog.nameFilters = [filter];
        openDialog.open();
    }

    FileDialog {
        id: saveDialog
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        onAccepted: dialogs.picked(selectedFile)
    }
    FileDialog {
        id: openDialog
        fileMode: FileDialog.OpenFile
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        onAccepted: dialogs.picked(selectedFile)
    }
}
