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
        if (pageStack.currentItem === page) {
            return;
        }
        pageStack.clear();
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
                text: i18n("Favorites")
                icon.name: "starred-symbolic"
                onTriggered: root.showPage(favoritesPage)
            },
            Kirigami.Action {
                text: i18n("History")
                icon.name: "view-history"
                onTriggered: root.showPage(historyPage)
            }
        ]
    }

    property SearchPage searchPage: SearchPage {}
    property TrackListPage favoritesPage: TrackListPage {
        title: i18n("Favorites")
        tracks: App.favorites
        emptyIcon: "starred-symbolic"
        emptyText: i18n("No favorites yet")
    }
    property TrackListPage historyPage: TrackListPage {
        title: i18n("History")
        tracks: App.history
        emptyIcon: "view-history"
        emptyText: i18n("Nothing played yet")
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
