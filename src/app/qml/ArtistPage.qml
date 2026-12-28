// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// An artist of the catalogue: top songs, then albums, singles and related
// artists, which open their own pages.
Kirigami.ScrollablePage {
    id: page

    required property string artistId
    //! Shown until the artist has loaded.
    property string initialTitle
    property ArtistDetails details: null

    signal openRequested(string kind, string itemId, string title)
    signal songsRequested(string songsId, string name)

    Component.onCompleted: details = App.artist(artistId)

    title: App.plain(details?.name || initialTitle)

    actions: [
        Kirigami.Action {
            text: i18n("Play")
            icon.name: "media-playback-start"
            enabled: (page.details?.topSongs.count ?? 0) > 0
            onTriggered: App.playAll(page.details.topSongs, false)
        },
        Kirigami.Action {
            text: i18n("Shuffle")
            icon.name: "media-playlist-shuffle"
            enabled: (page.details?.topSongs.count ?? 0) > 1
            onTriggered: App.playAll(page.details.topSongs, true)
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.gridUnit

        RowLayout {
            visible: !!page.details?.name
            spacing: Kirigami.Units.largeSpacing
            Layout.fillWidth: true

            Rectangle {
                color: Kirigami.Theme.alternateBackgroundColor
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: Kirigami.Units.gridUnit * 8
                Layout.preferredHeight: Kirigami.Units.gridUnit * 8

                Image {
                    anchors.fill: parent
                    source: page.details ? App.coverAtSize(page.details.thumbnail, 360) : ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: Kirigami.Units.smallSpacing

                Kirigami.Heading {
                    textFormat: Text.PlainText
                    level: 1
                    text: page.details?.name ?? ""
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                // Long: a few lines, the rest on a tap.
                Controls.Label {
                    textFormat: Text.PlainText
                    id: description
                    property bool expanded: false
                    text: page.details?.description ?? ""
                    visible: text.length > 0
                    wrapMode: Text.Wrap
                    maximumLineCount: expanded ? 1000 : 4
                    elide: Text.ElideRight
                    opacity: 0.7
                    Layout.fillWidth: true

                    TapHandler {
                        onTapped: description.expanded = !description.expanded
                    }
                }
            }
        }

        Kirigami.Heading {
            textFormat: Text.PlainText
            level: 2
            text: i18n("Top songs")
            visible: (page.details?.topSongs.count ?? 0) > 0
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: contentHeight
            visible: count > 0
            interactive: false
            model: page.details?.topSongs ?? null

            delegate: TrackDelegate {
                listModel: page.details.topSongs
            }
        }

        Controls.Button {
            visible: !!page.details?.songsId && page.details.topSongs.count > 0
            text: i18n("All songs")
            icon.name: "view-media-playlist"
            flat: true
            onClicked: page.songsRequested(page.details.songsId, page.details.name)
        }

        Repeater {
            model: page.details?.shelves ?? []

            delegate: CatalogShelf {
                required property var modelData
                Layout.fillWidth: true
                title: modelData.title
                items: modelData.items
                onOpenRequested: (kind, itemId, title) => page.openRequested(kind, itemId, title)
            }
        }

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            running: page.details?.busy ?? true
            visible: running
        }

        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            visible: !!page.details?.errorString
            icon.name: "dialog-error"
            text: i18n("The artist could not be loaded")
            explanation: App.plain(page.details?.errorString ?? "")
            helpfulAction: Kirigami.Action {
                text: i18n("Try again")
                icon.name: "view-refresh"
                onTriggered: page.details.reload()
            }
        }
    }
}
