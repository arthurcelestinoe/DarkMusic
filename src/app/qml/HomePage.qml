// SPDX-FileCopyrightText: 2027 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// The opening page: YouTube Music's suggestions, then the user's own music.
// It only asks for other pages; Main.qml owns the navigation.
Kirigami.ScrollablePage {
    id: page

    signal openRequested(string kind, string itemId, string title)
    //! "See all" on a shelf of songs.
    signal songsRequested(TrackListModel tracks, string title)
    signal playlistRequested(var playlistId)
    signal playlistsRequested()
    signal recentRequested()
    signal mostPlayedRequested()

    readonly property bool hasShelves: App.home.shelves.length > 0
    readonly property real coverSize: Kirigami.Units.gridUnit * 8

    title: i18n("Home")

    // Each visit: fetched again if what is shown is a few hours old.
    onVisibleChanged: {
        if (visible) {
            App.home.load();
        }
    }

    actions: Kirigami.Action {
        id: refreshAction
        text: i18n("Refresh")
        icon.name: "view-refresh"
        enabled: !App.home.busy
        onTriggered: App.home.refresh()
    }

    ColumnLayout {
        spacing: Kirigami.Units.gridUnit

        // An older copy on show: say so, rather than pass it for today's.
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: page.hasShelves && !App.home.busy && App.home.errorString.length > 0
            type: Kirigami.MessageType.Warning
            text: i18n("The home page could not be updated. This is the one from %1.", App.home.fetchedAt)
            actions: refreshAction
        }

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: App.home.busy && !page.hasShelves
            running: visible
        }

        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            visible: !page.hasShelves && !App.home.busy && App.home.errorString.length > 0
            icon.name: "dialog-error"
            text: i18n("The home page could not be loaded")
            explanation: i18n("Check the connection and try again. Your own music is below.")
            helpfulAction: refreshAction
        }

        Repeater {
            model: App.home.shelves

            delegate: ColumnLayout {
                id: shelf

                required property var modelData

                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing

                CatalogShelf {
                    Layout.fillWidth: true
                    visible: shelf.modelData.items.count > 0
                    title: shelf.modelData.title
                    items: shelf.modelData.items
                    onOpenRequested: (kind, itemId, title) => page.openRequested(kind, itemId, title)
                }
                LibraryShelf {
                    Layout.fillWidth: true
                    visible: shelf.modelData.tracks.count > 0
                    // The albums above have the title, when there are both.
                    title: shelf.modelData.items.count > 0 ? "" : shelf.modelData.title
                    tracks: shelf.modelData.tracks
                    emptyText: ""
                    onSeeAll: page.songsRequested(shelf.modelData.tracks, shelf.modelData.title)
                }
            }
        }

        // The user's own music, after the service's.
        ColumnLayout {
            Layout.fillWidth: true
            visible: App.playlists.list.count > 0
            spacing: Kirigami.Units.smallSpacing

            RowLayout {
                Layout.fillWidth: true

                Kirigami.Heading {
                    textFormat: Text.PlainText
                    level: 2
                    text: i18n("Your playlists")
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Controls.ToolButton {
                    text: i18n("See all")
                    onClicked: page.playlistsRequested()
                    Accessible.name: i18n("See all: %1", i18n("Your playlists"))
                }
            }

            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: contentItem.childrenRect.height
                orientation: ListView.Horizontal
                spacing: Kirigami.Units.smallSpacing
                clip: true
                model: App.playlists.list

                delegate: Controls.ItemDelegate {
                    id: card

                    required property var playlistId
                    required property string name
                    required property int trackCount
                    required property url thumbnail

                    width: page.coverSize + leftPadding + rightPadding
                    padding: Kirigami.Units.smallSpacing
                    onClicked: page.playlistRequested(playlistId)
                    Accessible.name: name

                    contentItem: ColumnLayout {
                        spacing: Kirigami.Units.smallSpacing

                        // Not Kirigami.ShadowedImage: it draws through a shader and
                        // comes out blank with the software renderer.
                        Rectangle {
                            color: Kirigami.Theme.alternateBackgroundColor
                            Layout.preferredWidth: page.coverSize
                            Layout.preferredHeight: page.coverSize

                            Kirigami.Icon {
                                anchors.centerIn: parent
                                width: Kirigami.Units.iconSizes.large
                                height: width
                                source: "view-media-playlist"
                                visible: cover.status !== Image.Ready
                            }
                            Image {
                                id: cover
                                anchors.fill: parent
                                source: App.coverAtSize(card.thumbnail, 360)
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                            }
                        }
                        Controls.Label {
                            textFormat: Text.PlainText
                            text: card.name
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Controls.Label {
                            textFormat: Text.PlainText
                            text: i18np("%1 song", "%1 songs", card.trackCount)
                            font: Kirigami.Theme.smallFont
                            elide: Text.ElideRight
                            opacity: 0.7
                            Layout.fillWidth: true
                        }
                    }
                }
            }
        }

        LibraryShelf {
            Layout.fillWidth: true
            visible: App.history.count > 0
            title: i18n("Recently played")
            tracks: App.history
            emptyText: ""
            onSeeAll: page.recentRequested()
        }

        LibraryShelf {
            Layout.fillWidth: true
            visible: App.mostPlayed.count > 0
            title: i18n("Most played")
            tracks: App.mostPlayed
            emptyText: ""
            onSeeAll: page.mostPlayedRequested()
        }
    }
}
