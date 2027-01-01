// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import org.kde.kirigami as Kirigami
import DarkMusic

// The user's playlists, the most recently changed first.
Kirigami.ScrollablePage {
    id: page

    signal playlistRequested(int playlistId)
    signal newPlaylistRequested()
    signal importRequested()

    title: i18n("Playlists")

    actions: [
        Kirigami.Action {
            id: newAction
            text: i18n("New playlist")
            icon.name: "list-add"
            onTriggered: page.newPlaylistRequested()
        },
        // A file exported from DarkMusic, on this device or another.
        Kirigami.Action {
            text: i18n("Import…")
            icon.name: "document-import"
            onTriggered: page.importRequested()
        }
    ]

    ListView {
        id: list
        model: App.playlists.list

        delegate: PlaylistRow {
            onClicked: page.playlistRequested(playlistId)
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0
            icon.name: "view-media-playlist"
            text: i18n("No playlists yet")
            helpfulAction: newAction
        }
    }
}
