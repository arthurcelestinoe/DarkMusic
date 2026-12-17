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

    // "Back" on the first page. Closing would end the music, so leave like the
    // home button does, which is also what Android does with other apps.
    onClosing: close => {
        if (Qt.platform.os === "android") {
            close.accepted = false;
            App.backgroundRequested();
        }
    }

    // Pages live for the whole session, so the search text and scroll
    // positions survive switching between them.
    function showPage(page) {
        hideNowPlaying();
        if (pageStack.depth === 1 && pageStack.currentItem === page) {
            return;
        }
        pageStack.clear();
        pageStack.push(page);
    }

    // Opens a page on top of the library, so that "back" returns there, also
    // when it comes from a drawer shortcut.
    function openFromLibrary(page) {
        hideNowPlaying();
        if (pageStack.currentItem === page) {
            return;
        }
        if (pageStack.depth > 0 && pageStack.get(0) === libraryPage) {
            pageStack.pop(libraryPage);
        } else {
            showPage(libraryPage);
        }
        pageStack.push(page);
    }

    function openPlaylist(id) {
        App.playlists.open(id);
        if (pageStack.currentItem !== playlistPage) {
            pageStack.pop(playlistsPage);
            pageStack.push(playlistPage);
        }
    }

    // The now-playing page is a layer: it covers the pages without touching them.
    readonly property bool nowPlayingVisible: pageStack.layers.depth > 1

    function showNowPlaying() {
        if (!nowPlayingVisible) {
            pageStack.layers.push(nowPlayingComponent);
        }
    }

    function hideNowPlaying() {
        if (nowPlayingVisible) {
            pageStack.layers.pop();
        }
    }

    Component {
        id: nowPlayingComponent

        NowPlayingPage {
            onMinimizeRequested: root.hideNowPlaying()
        }
    }

    Component.onCompleted: showPage(searchPage)

    Connections {
        target: App
        function onFavoriteRemoved(title) {
            root.showPassiveNotification(i18n("Removed “%1” from favorites", title), "long", i18n("Undo"), () => App.undoRemoveFavorite());
        }
    }

    Connections {
        target: App.playlists
        function onChoiceRequested() {
            addToPlaylistDialog.open();
        }
        function onTrackAdded(title, playlist) {
            root.showPassiveNotification(i18n("Added “%1” to %2", title, playlist));
        }
        function onTrackAlreadyThere(title, playlist) {
            root.showPassiveNotification(i18n("“%1” is already in %2", title, playlist));
        }
        function onTrackRemoved(title, playlist) {
            root.showPassiveNotification(i18n("Removed “%1” from %2", title, playlist), "long", i18n("Undo"), () => App.playlists.undoRemoveTrack());
        }
        function onFailed() {
            root.showPassiveNotification(i18n("The playlist could not be changed"));
        }
    }

    AddToPlaylistDialog {
        id: addToPlaylistDialog
        onNewPlaylistRequested: newPlaylistForTrackDialog.ask("")
    }

    PlaylistNameDialog {
        id: newPlaylistForTrackDialog
        title: i18n("New playlist")
        acceptText: i18n("Create and add")
        onNameAccepted: name => App.playlists.createWithChosen(name)
    }

    PlaylistNameDialog {
        id: newPlaylistDialog
        title: i18n("New playlist")
        acceptText: i18n("Create")
        onNameAccepted: name => App.playlists.create(name)
    }

    PlaylistNameDialog {
        id: renamePlaylistDialog
        title: i18n("Rename playlist")
        acceptText: i18n("Rename")
        onNameAccepted: name => App.playlists.renameOpen(name)
    }

    Kirigami.PromptDialog {
        id: deletePlaylistDialog
        title: i18n("Delete playlist?")
        subtitle: i18n("“%1” will be deleted. This cannot be undone.", App.playlists.openName)
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18n("Delete")
            icon.name: "edit-delete"
            onTriggered: {
                deletePlaylistDialog.close();
                root.pageStack.pop(playlistsPage);
                App.playlists.deleteOpen();
            }
        }
    }

    globalDrawer: Kirigami.GlobalDrawer {
        isMenu: false
        modal: !root.wideScreen
        collapsible: true
        collapsed: !root.wideScreen
        showHeaderWhenCollapsed: true
        // Its button would float over the now-playing page.
        handleVisible: !root.nowPlayingVisible && modal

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
                onTriggered: root.openFromLibrary(favoritesPage)
            },
            Kirigami.Action {
                text: i18n("Recently played")
                icon.name: "view-history-symbolic"
                onTriggered: root.openFromLibrary(historyPage)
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
            title: i18n("Recently played")
            tracks: App.history
            emptyIcon: "view-history-symbolic"
            emptyText: i18n("Nothing played yet")
        }

        LibraryPage {
            id: libraryPage
            onFavoritesRequested: root.openFromLibrary(favoritesPage)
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

        PlaylistsPage {
            id: playlistsPage
            onPlaylistRequested: id => root.openPlaylist(id)
            onNewPlaylistRequested: newPlaylistDialog.ask("")
        }

        TrackListPage {
            id: playlistPage
            title: App.playlists.openName
            tracks: App.playlists.openTracks
            emptyText: i18n("This playlist is empty")
            removable: true
            onRemoveRequested: row => App.playlists.removeTrack(row)

            actions: [
                Kirigami.Action {
                    text: i18n("Rename")
                    icon.name: "edit-rename"
                    onTriggered: renamePlaylistDialog.ask(App.playlists.openName)
                },
                Kirigami.Action {
                    text: i18n("Delete")
                    icon.name: "edit-delete"
                    onTriggered: deletePlaylistDialog.open()
                }
            ]
        }
    }

    // Android 15+ draws apps edge to edge: the system navigation bar covers the
    // bottom of the window. SafeArea says by how much (0 on the desktop).
    readonly property real systemBarHeight: SafeArea.margins.bottom

    footer: ColumnLayout {
        id: windowFooter
        spacing: 0

        // Kirigami moves the footer left by the width of the sidebar, as if it
        // were inside contentItem. Where Qt puts it in the window itself, that
        // pushes it off the edge, so move it back.
        transform: Translate {
            x: windowFooter.parent === root.contentItem ? 0 : -windowFooter.x
        }

        PlayerBar {
            id: playerBar
            Layout.fillWidth: true
            visible: App.player.state !== Player.Idle && !root.nowPlayingVisible
            systemBarHeight: root.systemBarHeight
            onExpandRequested: root.showNowPlaying()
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
