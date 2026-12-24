import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// One row of a TrackListModel: click plays, the star toggles the favourite, and the
// menu (also on long press) has the rest.
Controls.ItemDelegate {
    // Not "delegate": inside the menu that would be Menu.delegate.
    id: trackRow

    required property var listModel
    required property int index
    required property string title
    required property string artists
    required property string album
    required property int duration
    required property url thumbnail
    required property bool favorite
    property bool removable: false
    //! Off where every row has the same cover, or album (an album's page).
    property bool showThumbnail: true
    property bool showAlbum: true
    //! The row of the queue that is playing.
    property bool current: false

    signal removeRequested()

    width: ListView.view.width
    onClicked: App.play(listModel, index)
    onPressAndHold: openMenu()

    function openMenu() {
        menuComponent.createObject(menuButton).popup(menuButton, 0, menuButton.height);
    }

    // Built on demand: a menu per row would slow down long lists.
    Component {
        id: menuComponent

        Controls.Menu {
            id: menu
            onClosed: destroy()

            Controls.MenuItem {
                text: i18n("Add to playlist…")
                icon.name: "media-playlist-append"
                onTriggered: App.playlists.choosePlaylistFor(trackRow.listModel, trackRow.index)
            }

            // "Go to" the album and each artist the service links. Not to the
            // album on its own page (showAlbum off).
            Instantiator {
                model: App.trackLinks(trackRow.listModel, trackRow.index)
                    .filter(link => trackRow.showAlbum || link.kind !== "album")
                delegate: Controls.MenuItem {
                    required property var modelData
                    text: modelData.kind === "album" ? i18n("Go to album: %1", modelData.title)
                                                     : i18n("Go to artist: %1", modelData.title)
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
                visible: trackRow.removable
                height: visible ? implicitHeight : 0
                onTriggered: trackRow.removeRequested()
            }
        }
    }

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        Image {
            visible: trackRow.showThumbnail
            source: trackRow.thumbnail
            Layout.preferredWidth: Kirigami.Units.iconSizes.large
            Layout.preferredHeight: Kirigami.Units.iconSizes.large
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            Controls.Label {
                text: trackRow.title
                font.bold: trackRow.current
                color: trackRow.current ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Controls.Label {
                text: trackRow.album && trackRow.showAlbum ? trackRow.artists + " · " + trackRow.album : trackRow.artists
                elide: Text.ElideRight
                opacity: 0.7
                Layout.fillWidth: true
            }
        }

        Controls.Label {
            text: Math.floor(trackRow.duration / 60) + ":" + String(trackRow.duration % 60).padStart(2, "0")
            opacity: 0.7
            visible: trackRow.duration > 0
        }

        Controls.ToolButton {
            icon.name: trackRow.favorite ? "starred-symbolic" : "non-starred-symbolic"
            onClicked: App.toggleFavorite(trackRow.listModel, trackRow.index)
            Controls.ToolTip.text: trackRow.favorite ? i18n("Remove from favorites") : i18n("Add to favorites")
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        }

        Controls.ToolButton {
            id: menuButton
            icon.name: "overflow-menu"
            Accessible.name: i18n("More actions")
            onClicked: trackRow.openMenu()
        }
    }
}
