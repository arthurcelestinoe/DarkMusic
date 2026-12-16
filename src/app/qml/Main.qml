import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

Kirigami.ApplicationWindow {
    id: root

    title: i18n("DarkMusic")
    minimumWidth: Kirigami.Units.gridUnit * 20
    minimumHeight: Kirigami.Units.gridUnit * 24
    width: Kirigami.Units.gridUnit * 40
    height: Kirigami.Units.gridUnit * 36

    // Pages live for the whole session, so the search text and scroll
    // positions survive switching between them.
    function showPage(page) {
        if (pageStack.depth === 1 && pageStack.currentItem === page) {
            return;
        }
        pageStack.clear();
        pageStack.push(page);
    }

    // Opens a page on top of the library, so that "back" returns there.
    function openFromLibrary(page) {
        pageStack.pop(libraryPage);
        pageStack.push(page);
    }

    Component.onCompleted: showPage(searchPage)

    Connections {
        target: App
        function onFavoriteRemoved(title) {
            root.showPassiveNotification(i18n("Removed “%1” from favorites", title), "long", i18n("Undo"), () => App.undoRemoveFavorite());
        }
    }

    globalDrawer: Kirigami.GlobalDrawer {
        isMenu: false
        modal: !root.wideScreen
        collapsible: true
        collapsed: !root.wideScreen
        showHeaderWhenCollapsed: true

        actions: [
            Kirigami.Action {
                text: i18n("Search")
                icon.name: "search"
                onTriggered: root.showPage(searchPage)
            },
            Kirigami.Action {
                text: i18n("Library")
                icon.name: "folder-library-symbolic"
                onTriggered: root.showPage(libraryPage)
            },
            Kirigami.Action {
                text: i18n("Favorites")
                icon.name: "starred-symbolic"
                onTriggered: root.showPage(favoritesPage)
            },
            Kirigami.Action {
                text: i18n("History")
                icon.name: "view-history-symbolic"
                onTriggered: root.showPage(historyPage)
            }
        ]
    }

    // The pages need a visual parent: PageRow deletes a page without one when it
    // leaves the stack, but gives a page that has one back to its parent.
    Item {
        id: pageStore
        visible: false

        SearchPage {
            id: searchPage
        }

        TrackListPage {
            id: favoritesPage
            title: i18n("Favorites")
            tracks: App.favorites
            emptyIcon: "starred-symbolic"
            emptyText: i18n("No favorites yet")
        }

        TrackListPage {
            id: historyPage
            title: i18n("History")
            tracks: App.history
            emptyIcon: "view-history-symbolic"
            emptyText: i18n("Nothing played yet")
        }

        LibraryPage {
            id: libraryPage
            onArtistsRequested: root.openFromLibrary(artistsPage)
            onAlbumsRequested: root.openFromLibrary(albumsPage)
            onPlaylistsRequested: root.openFromLibrary(playlistsPage)
            onRecentRequested: root.openFromLibrary(historyPage)
            onMostPlayedRequested: root.openFromLibrary(mostPlayedPage)
        }

        TrackListPage {
            id: mostPlayedPage
            title: i18n("Most played")
            tracks: App.mostPlayed
            emptyIcon: "view-media-chart"
            emptyText: i18n("Nothing played yet")
        }

        CollectionPage {
            id: artistsPage
            title: i18n("Artists")
            emptyIcon: "view-media-artist"
            emptyText: i18n("No favorite artists yet")
        }

        CollectionPage {
            id: albumsPage
            title: i18n("Albums")
            emptyIcon: "view-media-album-cover"
            emptyText: i18n("No favorite albums yet")
        }

        CollectionPage {
            id: playlistsPage
            title: i18n("Playlists")
            emptyIcon: "view-media-playlist"
            emptyText: i18n("No favorite playlists yet")
        }
    }

    // Android 15+ draws apps edge to edge: the system navigation bar covers the
    // bottom of the window. SafeArea says by how much (0 on the desktop).
    readonly property real systemBarHeight: SafeArea.margins.bottom

    footer: ColumnLayout {
        spacing: 0

        PlayerBar {
            id: playerBar
            Layout.fillWidth: true
            visible: App.player.state !== Player.Idle
            systemBarHeight: root.systemBarHeight
        }

        // Without the player bar, still keep the content clear of the system bar.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: root.systemBarHeight
            visible: !playerBar.visible && root.systemBarHeight > 0
            color: Kirigami.Theme.backgroundColor
        }
    }
}
