// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import DarkMusic

// Picks the playlist for the track that App.playlists is holding.
Kirigami.Dialog {
    id: dialog

    signal newPlaylistRequested()

    title: i18n("Add to playlist")
    preferredWidth: Kirigami.Units.gridUnit * 18
    standardButtons: Kirigami.Dialog.NoButton

    ListView {
        implicitHeight: contentHeight
        model: App.playlists.list

        header: Controls.ItemDelegate {
            width: ListView.view.width
            text: i18n("New playlist…")
            icon.name: "list-add"
            onClicked: {
                dialog.close();
                dialog.newPlaylistRequested();
            }
        }

        delegate: PlaylistRow {
            onClicked: {
                dialog.close();
                App.playlists.addChosenTo(playlistId);
            }
        }
    }
}
