// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// One album or artist in a list: click opens its page.
Controls.ItemDelegate {
    id: row

    required property string kind
    required property string itemId
    required property string title
    required property string subtitle
    required property url thumbnail

    signal openRequested(string kind, string itemId, string title)

    width: ListView.view.width
    onClicked: openRequested(kind, itemId, title)
    Accessible.name: subtitle ? i18nc("album or artist, details", "%1, %2", title, subtitle) : title

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        Rectangle {
            color: Kirigami.Theme.alternateBackgroundColor
            Layout.preferredWidth: Kirigami.Units.iconSizes.large
            Layout.preferredHeight: Kirigami.Units.iconSizes.large

            Image {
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
                text: row.title
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Controls.Label {
                textFormat: Text.PlainText
                text: row.subtitle
                visible: text.length > 0
                elide: Text.ElideRight
                opacity: 0.7
                Layout.fillWidth: true
            }
        }

        Kirigami.Icon {
            source: "go-next"
            Layout.preferredWidth: Kirigami.Units.iconSizes.small
            Layout.preferredHeight: Kirigami.Units.iconSizes.small
            opacity: 0.7
        }
    }
}
