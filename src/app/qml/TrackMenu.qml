// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import DarkMusic

// The actions on one song of a TrackListModel. Made when opened, and gone when
// closed: a menu per row would slow down long lists.
Controls.Menu {
    id: menu

    required property var listModel
    required property int row
    required property string videoId
    //! Off on the album's own page.
    property bool showAlbum: true
    property bool removable: false

    signal removeRequested()

    // Songs saved by older versions know no links: they are looked up when
    // the menu opens, and join it when found.
    property var links: App.trackLinks(listModel, row)

    onClosed: destroy()
    Component.onCompleted: App.findTrackLinks(listModel, row)

    Connections {
        target: App
        function onTrackLinksFound(videoId) {
            if (videoId === menu.videoId) {
                menu.links = App.trackLinks(menu.listModel, menu.row);
            }
        }
    }

    Controls.MenuItem {
        text: i18n("Add to playlist…")
        icon.name: "media-playlist-append"
        onTriggered: App.playlists.choosePlaylistFor(menu.listModel, menu.row)
    }

    // "Go to" the album and each artist the service links.
    Instantiator {
        model: menu.links.filter(link => menu.showAlbum || link.kind !== "album")
        delegate: Controls.MenuItem {
            required property var modelData
            text: App.plain(modelData.kind === "album" ? i18n("Go to album: %1", modelData.title)
                                                       : i18n("Go to artist: %1", modelData.title))
            icon.name: modelData.kind === "album" ? "view-media-album-cover" : "view-media-artist"
            onTriggered: App.catalogRequested(modelData.kind, modelData.itemId, modelData.title)
        }
        // After "Add to playlist…".
        onObjectAdded: (index, object) => menu.insertItem(index + 1, object)
        onObjectRemoved: (index, object) => menu.removeItem(object)
    }

    Controls.MenuItem {
        text: i18n("Remove from this playlist")
        icon.name: "list-remove"
        visible: menu.removable
        height: visible ? implicitHeight : 0
        onTriggered: menu.removeRequested()
    }
}
