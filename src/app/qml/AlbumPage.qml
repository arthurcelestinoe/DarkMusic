// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// An album of the catalogue: its tracks, to play all or one by one.
Kirigami.ScrollablePage {
    id: page

    required property string albumId
    //! Shown until the album has loaded.
    property string initialTitle
    // Made once the id is set; it lives as long as the page.
    property AlbumDetails details: null

    signal artistRequested(string artistId, string name)

    Component.onCompleted: details = App.album(albumId)

    title: App.plain(details?.title || initialTitle)

    actions: [
        Kirigami.Action {
            text: i18n("Play")
            icon.name: "media-playback-start"
            enabled: (page.details?.tracks.count ?? 0) > 0
            onTriggered: App.playAll(page.details.tracks, false)
        },
        Kirigami.Action {
            text: i18n("Shuffle")
            icon.name: "media-playlist-shuffle"
            enabled: (page.details?.tracks.count ?? 0) > 1
            onTriggered: App.playAll(page.details.tracks, true)
        }
    ]

    function formatTotal(seconds) {
        const minutes = Math.round(seconds / 60);
        if (minutes < 60) {
            return i18np("%1 minute", "%1 minutes", minutes);
        }
        return i18n("%1 h %2 min", Math.floor(minutes / 60), minutes % 60);
    }

    ListView {
        id: list
        model: page.details?.tracks ?? null

        // Always there, even empty while loading: a header that grows later is
        // left scrolled out of view by the ListView.
        header: RowLayout {
            width: ListView.view.width
            spacing: Kirigami.Units.largeSpacing

            Rectangle {
                color: Kirigami.Theme.alternateBackgroundColor
                Layout.margins: Kirigami.Units.largeSpacing
                Layout.preferredWidth: Kirigami.Units.gridUnit * 8
                Layout.preferredHeight: Kirigami.Units.gridUnit * 8

                Image {
                    anchors.fill: parent
                    source: page.details ? App.coverAtSize(page.details.thumbnail, 544) : ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.rightMargin: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.smallSpacing

                Kirigami.Heading {
                    textFormat: Text.PlainText
                    level: 1
                    text: page.details?.title ?? ""
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                // The artist opens its page, when the service links one.
                Controls.ToolButton {
                    visible: !!page.details?.artistId
                    // A button has no textFormat, and the Breeze style (Android)
                    // shows a text that looks like HTML as HTML.
                    text: App.plain(page.details?.artists ?? "")
                    icon.name: "view-media-artist"
                    Layout.leftMargin: -leftPadding
                    onClicked: page.artistRequested(page.details.artistId, page.details.artists)
                    Accessible.name: i18n("Artist: %1", page.details?.artists ?? "")
                }
                Controls.Label {
                    textFormat: Text.PlainText
                    visible: !page.details?.artistId
                    text: page.details?.artists ?? ""
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Controls.Label {
                    textFormat: Text.PlainText
                    text: [page.details?.type, page.details?.year].filter(x => !!x).join(" · ")
                    visible: text.length > 0
                    opacity: 0.7
                    Layout.fillWidth: true
                }
                Controls.Label {
                    textFormat: Text.PlainText
                    readonly property TrackListModel tracks: page.details?.tracks ?? null
                    visible: (tracks?.count ?? 0) > 0
                    text: tracks ? i18np("%1 song", "%1 songs", tracks.count) + (tracks.totalDuration > 0 ? " · " + page.formatTotal(tracks.totalDuration) : "") : ""
                    opacity: 0.7
                    Layout.fillWidth: true
                }
            }
        }

        delegate: TrackDelegate {
            listModel: page.details.tracks
            // All the same cover and album: the header shows them.
            showThumbnail: false
            showAlbum: false
        }

        Controls.BusyIndicator {
            anchors.centerIn: parent
            running: page.details?.busy ?? true
            visible: running
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: !!page.details?.errorString
            icon.name: "dialog-error"
            text: i18n("The album could not be loaded")
            explanation: App.plain(page.details?.errorString ?? "")
            helpfulAction: Kirigami.Action {
                text: i18n("Try again")
                icon.name: "view-refresh"
                onTriggered: page.details.reload()
            }
        }
    }
}
