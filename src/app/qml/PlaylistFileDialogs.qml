// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtCore
import QtQuick
import QtQuick.Dialogs
import DarkMusic

// The system's pickers for playlist files, on Android: they give content://
// URLs, which PlaylistManager reads and writes as they are. The desktop uses
// FilePicker instead.
Item {
    id: dialogs

    required property string filter

    function exportOpen() {
        // Android takes the name of the file to suggest from here.
        exportDialog.selectedFile = exportDialog.currentFolder + "/" + App.playlists.exportFileName();
        exportDialog.open();
    }
    function importFile() {
        importDialog.open();
    }

    FileDialog {
        id: exportDialog
        title: i18n("Export playlist")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [dialogs.filter]
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        onAccepted: App.playlists.exportOpen(selectedFile)
    }
    FileDialog {
        id: importDialog
        title: i18n("Import playlist")
        fileMode: FileDialog.OpenFile
        nameFilters: [dialogs.filter]
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        onAccepted: App.playlists.importFile(selectedFile, i18n("Imported playlist"))
    }
}
