// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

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
    required property string videoId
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
    //! A handle to drag the row elsewhere in `listView`. The row must not be the
    //! view's delegate itself, but inside it (ListItemDragHandle moves it).
    property bool reorderable: false
    property ListView listView

    signal removeRequested()
    //! While dragged: a step from row `from` to row `to`.
    signal moveRequested(int from, int to)
    //! Let go: the place reached is the one to keep.
    signal moveFinished()

    width: ListView.view.width
    // Touch has no hover: what Qt makes of a finger sticks to the last row
    // touched (or dragged) and leaves it drawn as hovered.
    hoverEnabled: !Kirigami.Settings.tabletMode
    onClicked: App.play(listModel, index)
    onPressAndHold: openMenu()

    function openMenu() {
        menuComponent.createObject(menuButton).popup(menuButton, 0, menuButton.height);
    }

    Component {
        id: menuComponent

        TrackMenu {
            listModel: trackRow.listModel
            row: trackRow.index
            videoId: trackRow.videoId
            showAlbum: trackRow.showAlbum
            removable: trackRow.removable
            onRemoveRequested: trackRow.removeRequested()
        }
    }

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        // Only where rows can be moved: hidden, the handle still lays itself
        // out, in a binding loop on its width (Breeze, on Android).
        Loader {
            active: trackRow.reorderable
            visible: active
            sourceComponent: Component {
                Kirigami.ListItemDragHandle {
                    id: dragHandle
                    listItem: trackRow
                    listView: trackRow.listView
                    onMoveRequested: (from, to) => trackRow.moveRequested(from, to)
                    onDropped: {
                        // Lifted out of the list and back, the row never hears that the
                        // pointer left: it would stay drawn as hovered.
                        if (trackRow.hoverEnabled) {
                            trackRow.hoverEnabled = false;
                            trackRow.hoverEnabled = Qt.binding(() => !Kirigami.Settings.tabletMode);
                        }
                        trackRow.moveFinished();
                    }
                    // Moved with the keyboard (Space, then the arrows) until it leaves that
                    // mode. Kirigami has that mode since 6.26; older ones lack the signal.
                    Connections {
                        target: dragHandle
                        ignoreUnknownSignals: true
                        function onReorderModeActiveChanged() {
                            if (!dragHandle.reorderModeActive) {
                                trackRow.moveFinished();
                            }
                        }
                    }
                }
            }
        }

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
                textFormat: Text.PlainText
                text: trackRow.title
                font.bold: trackRow.current
                color: trackRow.current ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Controls.Label {
                textFormat: Text.PlainText
                text: trackRow.album && trackRow.showAlbum ? trackRow.artists + " · " + trackRow.album : trackRow.artists
                elide: Text.ElideRight
                opacity: 0.7
                Layout.fillWidth: true
            }
        }

        Controls.Label {
            textFormat: Text.PlainText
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
