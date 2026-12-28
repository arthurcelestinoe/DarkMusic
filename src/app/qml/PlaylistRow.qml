// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// One row of a PlaylistListModel: cover, name, number of songs, and whether it
// is kept offline.
Controls.ItemDelegate {
    id: row

    required property int playlistId
    required property string name
    required property int trackCount
    required property url thumbnail
    required property bool offline

    width: ListView.view.width

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        Item {
            Layout.preferredWidth: Kirigami.Units.iconSizes.large
            Layout.preferredHeight: Kirigami.Units.iconSizes.large

            Kirigami.Icon {
                anchors.centerIn: parent
                width: Kirigami.Units.iconSizes.medium
                height: width
                source: "view-media-playlist"
                visible: cover.status !== Image.Ready
            }
            Image {
                id: cover
                anchors.fill: parent
                source: row.thumbnail
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            Controls.Label {
                textFormat: Text.PlainText
                text: row.name
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Controls.Label {
                textFormat: Text.PlainText
                text: i18np("%1 song", "%1 songs", row.trackCount)
                opacity: 0.7
                Layout.fillWidth: true
            }
        }
        Kirigami.Icon {
            source: "download"
            visible: row.offline
            implicitWidth: Kirigami.Units.iconSizes.small
            implicitHeight: implicitWidth
            opacity: 0.7
            Accessible.name: i18n("Kept offline")
        }
    }
}
