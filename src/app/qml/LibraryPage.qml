// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// The user's collection at a glance. It only asks for other pages; Main.qml
// owns the navigation.
Kirigami.ScrollablePage {
    id: page

    signal favoritesRequested()
    signal artistsRequested()
    signal albumsRequested()
    signal playlistsRequested()
    signal recentRequested()
    signal mostPlayedRequested()

    title: i18n("Library")

    ColumnLayout {
        spacing: Kirigami.Units.gridUnit

        GridLayout {
            Layout.fillWidth: true
            columns: page.width < Kirigami.Units.gridUnit * 24 ? 2 : 4
            rowSpacing: Kirigami.Units.largeSpacing
            columnSpacing: Kirigami.Units.largeSpacing

            LibraryTile {
                iconName: "starred-symbolic"
                label: i18n("Favorites")
                onClicked: page.favoritesRequested()
            }
            LibraryTile {
                iconName: "view-media-artist"
                label: i18n("Artists")
                onClicked: page.artistsRequested()
            }
            LibraryTile {
                iconName: "view-media-album-cover"
                label: i18n("Albums")
                onClicked: page.albumsRequested()
            }
            LibraryTile {
                iconName: "view-media-playlist"
                label: i18n("Playlists")
                onClicked: page.playlistsRequested()
            }
        }

        LibraryShelf {
            Layout.fillWidth: true
            title: i18n("Recently played")
            tracks: App.history
            emptyText: i18n("Songs you play will show up here.")
            onSeeAll: page.recentRequested()
        }

        LibraryShelf {
            Layout.fillWidth: true
            title: i18n("Most played")
            tracks: App.mostPlayed
            emptyText: i18n("The songs you play the most will show up here.")
            onSeeAll: page.mostPlayedRequested()
        }
    }
}
