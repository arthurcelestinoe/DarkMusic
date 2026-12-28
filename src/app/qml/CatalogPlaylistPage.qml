// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// A playlist of the service (YouTube Music's or a user's): its tracks, to play
// all or one by one.
Kirigami.ScrollablePage {
    id: page

    required property string playlistId
    //! Shown until the playlist has loaded.
    property string initialTitle
    // Made once the id is set; it lives as long as the page.
    property CatalogPlaylistDetails details: null

    //! Its copy in the library, by id (App.playlists).
    signal savedPlaylistRequested(var id)

    Component.onCompleted: details = App.catalogPlaylist(playlistId)

    readonly property bool saved: (details?.savedId ?? 0) > 0
    readonly property bool loaded: !!details && !details.busy && !details.errorString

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
        },
        // A copy in the library: to keep, and to change (rename, remove tracks).
        Kirigami.Action {
            text: page.saved ? i18n("Open in library") : i18n("Save to library")
            icon.name: page.saved ? "folder-library-symbolic" : "document-save"
            enabled: page.saved || page.loaded
            onTriggered: {
                if (page.saved) {
                    page.savedPlaylistRequested(page.details.savedId);
                } else if (!page.details.complete) {
                    applicationWindow().showPassiveNotification(i18n("This playlist is too long to save"));
                } else if (page.details.saveToLibrary() > 0) {
                    applicationWindow().showPassiveNotification(i18n("Saved to the library"));
                } else {
                    applicationWindow().showPassiveNotification(i18n("The playlist could not be saved"));
                }
            }
        },
        Kirigami.Action {
            text: i18n("Update copy in library")
            icon.name: "view-refresh"
            visible: page.saved
            enabled: page.loaded
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: {
                const details = page.details;
                if (!details.complete) {
                    applicationWindow().showPassiveNotification(i18n("This playlist is too long to save"));
                } else if (details.saveToLibrary() === 0) {
                    applicationWindow().showPassiveNotification(i18n("The playlist could not be saved"));
                } else if (details.undoable) {
                    // The copy's tracks were replaced, any the user added among them.
                    applicationWindow().showPassiveNotification(i18n("The copy in the library is up to date"), "long",
                                                                i18n("Undo"), () => details.undoUpdate());
                } else {
                    applicationWindow().showPassiveNotification(i18n("The copy in the library is up to date"));
                }
            }
        }
    ]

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
                Layout.alignment: Qt.AlignTop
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
                Layout.topMargin: Kirigami.Units.largeSpacing
                Layout.alignment: Qt.AlignTop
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
                Controls.Label {
                    textFormat: Text.PlainText
                    text: page.details?.author ?? ""
                    visible: text.length > 0
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Controls.Label {
                    textFormat: Text.PlainText
                    text: page.details?.info ?? ""
                    visible: text.length > 0
                    wrapMode: Text.Wrap
                    opacity: 0.7
                    Layout.fillWidth: true
                }
                // Can be long: a few lines, the rest on a tap.
                Controls.Label {
                    textFormat: Text.PlainText
                    id: description
                    property bool expanded: false
                    text: page.details?.description ?? ""
                    visible: text.length > 0
                    wrapMode: Text.Wrap
                    maximumLineCount: expanded ? 1000 : 3
                    elide: Text.ElideRight
                    opacity: 0.7
                    Layout.fillWidth: true

                    TapHandler {
                        onTapped: description.expanded = !description.expanded
                    }
                }
            }
        }

        delegate: TrackDelegate {
            listModel: page.details.tracks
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
            text: i18n("The playlist could not be loaded")
            explanation: App.plain(page.details?.errorString ?? "")
            helpfulAction: Kirigami.Action {
                text: i18n("Try again")
                icon.name: "view-refresh"
                onTriggered: page.details.reload()
            }
        }
    }
}
