// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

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

    // Files go through the system's picker: FilePicker on the desktop,
    // QtQuick.Dialogs on Android (see FilePicker.h). `onPicked` gets its URL.
    function pickFileToSave(title, fileName, filter, onPicked) {
        if (FilePicker.available) {
            FilePicker.save(title, fileName, filter, onPicked);
        } else {
            androidFileDialogs.item.save(title, fileName, filter, onPicked);
        }
    }
    function pickFileToOpen(title, filter, onPicked) {
        if (FilePicker.available) {
            FilePicker.open(title, filter, onPicked);
        } else {
            androidFileDialogs.item.open(title, filter, onPicked);
        }
    }

    readonly property string playlistFilter: i18n("DarkMusic playlists (*.json)")
    function exportOpenPlaylist() {
        pickFileToSave(i18n("Export playlist"), App.playlists.exportFileName(), playlistFilter, file => App.playlists.exportOpen(file));
    }
    function importPlaylist() {
        pickFileToOpen(i18n("Import playlist"), playlistFilter, file => App.playlists.importFile(file, i18n("Imported playlist")));
    }

    readonly property string backupFilter: i18n("DarkMusic backups (*.json)")
    function backUp() {
        pickFileToSave(i18n("Back up"), App.backup.fileName(), backupFilter, file => App.backup.save(file));
    }
    function restoreBackup() {
        pickFileToOpen(i18n("Restore"), backupFilter, file => App.backup.inspect(file));
    }

    // The favourites are a playlist, shown on the same page as the others.
    function openFavorites() {
        App.playlists.open(App.playlists.favoritesId);
        openFromLibrary(playlistPage);
    }

    function openPlaylist(id) {
        App.playlists.open(id);
        if (pageStack.currentItem !== playlistPage) {
            pageStack.pop(playlistsPage);
            pageStack.push(playlistPage);
        }
    }

    // Album, artist and playlist pages are made for each visit and stack up: an
    // album, its artist, another album... "Back" walks through them.
    function openCatalog(kind, itemId, title) {
        hideNowPlaying();
        const current = pageStack.currentItem;
        if (current && (current.albumId === itemId || current.artistId === itemId || current.playlistId === itemId)) {
            return; // "go to artist" from that artist's own page
        }
        if (kind === "album") {
            pageStack.push(albumPageComponent, {albumId: itemId, initialTitle: title});
        } else if (kind === "playlist") {
            pageStack.push(catalogPlaylistPageComponent, {playlistId: itemId, initialTitle: title});
        } else {
            pageStack.push(artistPageComponent, {artistId: itemId, initialTitle: title});
        }
    }

    Component {
        id: albumPageComponent
        AlbumPage {
            onArtistRequested: (artistId, name) => root.openCatalog("artist", artistId, name)
        }
    }

    Component {
        id: catalogPlaylistPageComponent
        CatalogPlaylistPage {
            onSavedPlaylistRequested: id => root.openLibraryPlaylist(id)
        }
    }

    //! A playlist of the library, from elsewhere: there as if opened from the
    //! library, so that "back" leads to its other playlists.
    function openLibraryPlaylist(id) {
        openFromLibrary(playlistsPage);
        openPlaylist(id);
    }

    Component {
        id: artistPageComponent
        ArtistPage {
            onOpenRequested: (kind, itemId, title) => root.openCatalog(kind, itemId, title)
            onSongsRequested: (songsId, name) => root.openSongs(songsId, name)
        }
    }

    //! All of an artist's songs (ArtistDetails.songsId).
    function openSongs(songsId, name) {
        hideNowPlaying();
        const details = App.catalogPlaylist(songsId);
        pageStack.push(songsPageComponent, {details: details, tracks: details.tracks, title: App.plain(i18n("Songs by %1", name))});
    }

    Component {
        id: songsPageComponent
        TrackListPage {
            // Kept here: the page is what keeps it alive.
            property CatalogPlaylistDetails details
            busy: details?.busy ?? false
            errorString: details?.errorString ?? ""
            onRetryRequested: details.reload()
        }
    }

    // Kirigami keeps the pages after the current one when going back, for
    // "forward", and shows them dimmed in the breadcrumb. In one column, where
    // nothing offers forward, they only clutter it: let them go once the slide
    // back is over. With several columns they are still on screen.
    Timer {
        id: trimForward
        interval: Kirigami.Units.longDuration * 2
        onTriggered: {
            while (!pageStack.wideMode && pageStack.depth > pageStack.currentIndex + 1) {
                pageStack.pop();
            }
        }
    }

    Connections {
        target: pageStack
        function onCurrentIndexChanged() {
            trimForward.restart();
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

    Component.onCompleted: showPage(homePage)

    Connections {
        target: App
        function onCatalogRequested(kind, itemId, title) {
            root.openCatalog(kind, itemId, title);
        }
        function onFavoriteRemoved(title) {
            root.showPassiveNotification(App.plain(i18n("Removed “%1” from favorites", title)), "long", i18n("Undo"), () => App.undoRemoveFavorite());
        }
    }

    Connections {
        target: App.playlists
        function onChoiceRequested() {
            addToPlaylistDialog.open();
        }
        function onTrackAdded(title, playlist) {
            root.showPassiveNotification(App.plain(i18n("Added “%1” to %2", title, playlist)));
        }
        function onTrackAlreadyThere(title, playlist) {
            root.showPassiveNotification(App.plain(i18n("“%1” is already in %2", title, playlist)));
        }
        function onTrackRemoved(title, playlist) {
            root.showPassiveNotification(App.plain(i18n("Removed “%1” from %2", title, playlist)), "long", i18n("Undo"), () => App.playlists.undoRemoveTrack());
        }
        function onSorted(playlist) {
            root.showPassiveNotification(App.plain(i18n("Sorted %1", playlist)), "long", i18n("Undo"), () => App.playlists.undoSort());
        }
        function onFailed() {
            root.showPassiveNotification(i18n("The playlist could not be changed"));
        }
        function onExported(playlist) {
            root.showPassiveNotification(App.plain(i18n("Exported %1", playlist)));
        }
        function onExportFailed() {
            root.showPassiveNotification(i18n("The playlist could not be saved to that file"));
        }
        function onImported(id, playlist, skipped) {
            root.showPassiveNotification(App.plain(skipped > 0
                ? i18np("Imported %2, without %1 song that could not be read", "Imported %2, without %1 songs that could not be read", skipped, playlist)
                : i18n("Imported %1", playlist)));
            root.openPlaylist(id);
        }
        function onImportFailed(newer) {
            root.showPassiveNotification(newer
                ? i18n("This playlist was exported by a newer DarkMusic: update it to import the playlist")
                : i18n("This file is not a DarkMusic playlist"), "long");
        }
    }

    // Android's pickers, in a file of their own: loaded only there, so that
    // the desktop packages need no QtQuick.Dialogs.
    Loader {
        id: androidFileDialogs
        active: !FilePicker.available
        sourceComponent: AndroidFileDialogs {}
    }

    Connections {
        target: App.backup
        function onSaved() {
            root.showPassiveNotification(i18n("Backed up"));
        }
        function onSaveFailed() {
            root.showPassiveNotification(i18n("The backup could not be saved to that file"));
        }
        function onInspected(playlists, favorites, plays, createdAt, skipped) {
            restoreDialog.summary = [
                createdAt ? i18n("Made on %1.", createdAt) : "",
                i18np("%1 playlist", "%1 playlists", playlists) + ", " + i18np("%1 favorite", "%1 favorites", favorites)
                    + ", " + i18np("%1 play in the history", "%1 plays in the history", plays) + ".",
                skipped > 0 ? i18np("%1 item could not be read and is left out.", "%1 items could not be read and are left out.", skipped) : "",
            ].filter(part => part.length > 0).join(" ");
            restoreDialog.open();
        }
        function onInspectFailed(newer) {
            root.showPassiveNotification(newer
                ? i18n("This backup was made by a newer DarkMusic: update it to restore the backup")
                : i18n("This file is not a DarkMusic backup"), "long");
        }
        function onRestored() {
            root.showPassiveNotification(i18n("Restored"));
        }
        function onRestoreFailed() {
            root.showPassiveNotification(i18n("The backup could not be restored. Nothing was changed."), "long");
        }
    }

    // Replace or merge, once the user has seen what the backup holds.
    Kirigami.PromptDialog {
        id: restoreDialog
        property string summary
        title: i18n("Restore backup?")
        subtitle: summary + "\n\n"
            + i18n("Merge adds what the backup has and this device has not. Replace puts the backup in place of the playlists, favorites, history and settings on this device: what is not in the backup is lost.")
        standardButtons: Kirigami.Dialog.Cancel
        onRejected: App.backup.cancel()
        customFooterActions: [
            Kirigami.Action {
                text: i18n("Merge")
                icon.name: "document-import"
                onTriggered: {
                    restoreDialog.close();
                    App.backup.restore(true);
                }
            },
            Kirigami.Action {
                text: i18n("Replace")
                icon.name: "edit-delete"
                onTriggered: {
                    restoreDialog.close();
                    App.backup.restore(false);
                }
            }
        ]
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

    // On both pages made of it: "Recently played" and "Most played".
    Kirigami.Action {
        id: clearHistoryAction
        text: i18n("Clear history")
        icon.name: "edit-clear-history"
        enabled: App.history.count > 0
        displayHint: Kirigami.DisplayHint.AlwaysHide
        onTriggered: clearHistoryDialog.open()
    }

    Kirigami.PromptDialog {
        id: clearHistoryDialog
        title: i18n("Clear history?")
        subtitle: i18n("What you played is forgotten, and so are your most played songs. Favorites and playlists stay. This cannot be undone.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18n("Clear")
            icon.name: "edit-clear-history"
            onTriggered: {
                clearHistoryDialog.close();
                App.clearHistory();
            }
        }
    }

    Kirigami.PromptDialog {
        id: deletePlaylistDialog
        title: i18n("Delete playlist?")
        subtitle: App.plain(i18n("“%1” will be deleted. This cannot be undone.", App.playlists.openName))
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

    //! All the songs of a shelf of the home page.
    Component {
        id: homeSongsPageComponent
        TrackListPage {}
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
                text: i18n("Home")
                icon.name: "go-home"
                onTriggered: root.showPage(homePage)
            },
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
                onTriggered: root.openFavorites()
            },
            Kirigami.Action {
                text: i18n("Recently played")
                icon.name: "view-history-symbolic"
                onTriggered: root.openFromLibrary(historyPage)
            },
            Kirigami.Action {
                separator: true
            },
            Kirigami.Action {
                text: i18n("Settings")
                icon.name: "settings-configure"
                onTriggered: root.showPage(settingsPage)
            }
        ]
    }

    // The pages need a visual parent: PageRow deletes a page without one when it
    // leaves the stack, but gives a page that has one back to its parent.
    Item {
        id: pageStore
        visible: false

        // Until first shown a page has no size of its own and takes its implicit
        // height, which a ScrollablePage derives from its list's contentHeight,
        // which depends on the list's height: a binding loop, once the list has
        // rows. A size breaks it; PageRow sets the real one when showing a page.
        Component.onCompleted: {
            for (const page of children) {
                page.width = root.width;
                page.height = root.height;
            }
        }

        SettingsPage {
            id: settingsPage
            onBackupRequested: root.backUp()
            onRestoreRequested: root.restoreBackup()
            onAboutRequested: {
                if (root.pageStack.currentItem !== aboutPage) {
                    root.pageStack.push(aboutPage);
                }
            }
        }

        Kirigami.AboutPage {
            id: aboutPage
            aboutData: App.aboutData
        }

        HomePage {
            id: homePage
            onOpenRequested: (kind, itemId, title) => root.openCatalog(kind, itemId, title)
            onSongsRequested: (tracks, title) => root.pageStack.push(homeSongsPageComponent, {tracks: tracks, title: App.plain(title)})
            onPlaylistRequested: id => root.openLibraryPlaylist(id)
            onPlaylistsRequested: root.openFromLibrary(playlistsPage)
            onRecentRequested: root.openFromLibrary(historyPage)
            onMostPlayedRequested: root.openFromLibrary(mostPlayedPage)
        }

        SearchPage {
            id: searchPage
            onOpenRequested: (kind, itemId, title) => root.openCatalog(kind, itemId, title)
        }

        TrackListPage {
            id: historyPage
            title: i18n("Recently played")
            tracks: App.history
            emptyIcon: "view-history-symbolic"
            emptyText: i18n("Nothing played yet")
            extraActions: clearHistoryAction
        }

        LibraryPage {
            id: libraryPage
            onFavoritesRequested: root.openFavorites()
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
            extraActions: clearHistoryAction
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
            onImportRequested: root.importPlaylist()
        }

        TrackListPage {
            id: playlistPage
            title: App.playlists.openIsFavorites ? i18n("Favorites") : App.plain(App.playlists.openName)
            tracks: App.playlists.openTracks
            emptyIcon: App.playlists.openIsFavorites ? "starred-symbolic" : "media-playlist-append"
            emptyText: App.playlists.openIsFavorites ? i18n("No favorites yet") : i18n("This playlist is empty")
            removable: true
            reorderable: true
            onRemoveRequested: row => App.playlists.removeTrack(row)
            onMoveRequested: (from, to) => App.playlists.moveTrack(from, to)
            onMoveFinished: App.playlists.finishMove()
            status: !App.playlists.openOffline ? ""
                : App.playlists.openDownloaded >= App.playlists.openTracks.count ? i18n("Available offline")
                : App.playlists.offlineOutOfSpace
                ? i18n("Not enough space on the device: %1 of %2 downloaded", App.playlists.openDownloaded, App.playlists.openTracks.count)
                : App.playlists.offlineHeld
                ? i18n("Waiting for Wi-Fi: %1 of %2 downloaded", App.playlists.openDownloaded, App.playlists.openTracks.count)
                : i18n("Downloading for offline: %1 of %2", App.playlists.openDownloaded, App.playlists.openTracks.count)

            // After Play and Shuffle: `actions` would replace them.
            extraActions: [
                // Its tracks stay on the device, those added later too.
                Kirigami.Action {
                    text: i18n("Keep offline")
                    icon.name: "download"
                    checkable: true
                    checked: App.playlists.openOffline
                    visible: App.playlists.offlineSupported
                    displayHint: Kirigami.DisplayHint.KeepVisible
                    onTriggered: App.playlists.openOffline = checked
                },
                // For good: the order chosen replaces the one made by hand
                // (which "Undo" brings back).
                Kirigami.Action {
                    text: i18n("Sort")
                    icon.name: "view-sort"
                    enabled: App.playlists.openTracks.count > 1

                    Kirigami.Action {
                        text: i18n("Title, A to Z")
                        onTriggered: App.playlists.sortOpen("title", false)
                    }
                    Kirigami.Action {
                        text: i18n("Title, Z to A")
                        onTriggered: App.playlists.sortOpen("title", true)
                    }
                    Kirigami.Action {
                        text: i18n("Duration, shortest first")
                        onTriggered: App.playlists.sortOpen("duration", false)
                    }
                    Kirigami.Action {
                        text: i18n("Duration, longest first")
                        onTriggered: App.playlists.sortOpen("duration", true)
                    }
                    Kirigami.Action {
                        text: i18n("Date added, oldest first")
                        onTriggered: App.playlists.sortOpen("added", false)
                    }
                    Kirigami.Action {
                        text: i18n("Date added, newest first")
                        onTriggered: App.playlists.sortOpen("added", true)
                    }
                },
                Kirigami.Action {
                    text: i18n("Export…")
                    icon.name: "document-export"
                    enabled: App.playlists.openTracks.count > 0
                    onTriggered: root.exportOpenPlaylist()
                },
                Kirigami.Action {
                    text: i18n("Rename")
                    icon.name: "edit-rename"
                    visible: !App.playlists.openIsFavorites
                    onTriggered: renamePlaylistDialog.ask(App.playlists.openName)
                },
                Kirigami.Action {
                    text: i18n("Delete")
                    icon.name: "edit-delete"
                    visible: !App.playlists.openIsFavorites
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
