// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// A titled row of covers that scrolls sideways. Clicking one plays the list
// from there, a long press (or right click) opens the song's menu; "See all"
// opens the full page.
ColumnLayout {
    id: shelf

    required property string title
    required property TrackListModel tracks
    required property string emptyText
    readonly property real coverSize: Kirigami.Units.gridUnit * 8

    signal seeAll()

    spacing: Kirigami.Units.smallSpacing

    RowLayout {
        Layout.fillWidth: true

        Kirigami.Heading {
            textFormat: Text.PlainText
            level: 2
            text: shelf.title
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        Controls.ToolButton {
            text: i18n("See all")
            visible: shelf.tracks.count > 0
            onClicked: shelf.seeAll()
            Accessible.name: i18n("See all: %1", shelf.title)
        }
    }

    Controls.Label {
        textFormat: Text.PlainText
        text: shelf.emptyText
        visible: shelf.tracks.count === 0
        opacity: 0.7
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    Component {
        id: menuComponent
        TrackMenu {
            listModel: shelf.tracks
            row: -1
            videoId: ""
        }
    }

    ListView {
        id: covers

        Layout.fillWidth: true
        Layout.preferredHeight: contentItem.childrenRect.height
        visible: shelf.tracks.count > 0
        orientation: ListView.Horizontal
        spacing: Kirigami.Units.smallSpacing
        clip: true
        model: shelf.tracks

        delegate: Controls.ItemDelegate {
            id: card

            required property int index
            required property string videoId
            required property string title
            required property string artists
            required property url thumbnail

            width: shelf.coverSize + leftPadding + rightPadding
            padding: Kirigami.Units.smallSpacing
            onClicked: App.play(shelf.tracks, index)
            onPressAndHold: openMenu()
            function openMenu() {
                menuComponent.createObject(card, {row: card.index, videoId: card.videoId}).popup();
            }

            TapHandler {
                // A mouse's right button only. With Qt 6.12 on Android a touch
                // reached this handler too, opening the menu on every tap; a
                // touch opens it with a long press instead (onPressAndHold).
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                acceptedButtons: Qt.RightButton
                onTapped: card.openMenu()
            }
            Accessible.name: i18nc("song, artists", "%1, %2", title, artists)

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
                        // Songs saved by older versions have tiny covers.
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
                    text: card.artists
                    font: Kirigami.Theme.smallFont
                    elide: Text.ElideRight
                    opacity: 0.7
                    Layout.fillWidth: true
                }
            }
        }
    }
}
