// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// A titled row of albums or artists that scrolls sideways. Clicking one asks
// for its page.
ColumnLayout {
    id: shelf

    required property string title
    required property CatalogListModel items
    readonly property real coverSize: Kirigami.Units.gridUnit * 8

    signal openRequested(string kind, string itemId, string title)

    spacing: Kirigami.Units.smallSpacing

    Kirigami.Heading {
        textFormat: Text.PlainText
        level: 2
        text: shelf.title
        elide: Text.ElideRight
        Layout.fillWidth: true
    }

    ListView {
        Layout.fillWidth: true
        Layout.preferredHeight: contentItem.childrenRect.height
        orientation: ListView.Horizontal
        spacing: Kirigami.Units.smallSpacing
        clip: true
        model: shelf.items

        delegate: Controls.ItemDelegate {
            id: card

            required property string kind
            required property string itemId
            required property string title
            required property string subtitle
            required property url thumbnail

            width: shelf.coverSize + leftPadding + rightPadding
            padding: Kirigami.Units.smallSpacing
            onClicked: shelf.openRequested(kind, itemId, title)
            Accessible.name: subtitle ? i18nc("album or artist, details", "%1, %2", title, subtitle) : title

            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing

                // Not Kirigami.ShadowedImage: it draws through a shader and comes
                // out blank with the software renderer.
                Rectangle {
                    color: Kirigami.Theme.alternateBackgroundColor
                    Layout.preferredWidth: shelf.coverSize
                    Layout.preferredHeight: shelf.coverSize

                    Image {
                        anchors.fill: parent
                        source: App.coverAtSize(card.thumbnail, 360)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                }
                Controls.Label {
                    textFormat: Text.PlainText
                    text: card.title
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Controls.Label {
                    textFormat: Text.PlainText
                    text: card.subtitle
                    font: Kirigami.Theme.smallFont
                    elide: Text.ElideRight
                    opacity: 0.7
                    Layout.fillWidth: true
                }
            }
        }
    }
}
