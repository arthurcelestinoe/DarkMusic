import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// The track that is playing, with all the controls and the queue. Main.qml
// shows it as a layer over everything else, in place of the player bar.
Kirigami.Page {
    id: page

    readonly property Player player: App.player
    property bool queueVisible: false
    //! Room for the cover and the queue next to each other.
    readonly property bool wide: width > Kirigami.Units.gridUnit * 44

    signal minimizeRequested()

    function formatTime(ms) {
        const s = Math.floor(ms / 1000);
        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0");
    }

    title: i18n("Now playing")
    // It has a header of its own, with a button to minimize instead of "back".
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    padding: Kirigami.Units.gridUnit
    // Kirigami adds the status bar here, but the header already clears it.
    topPadding: padding

    onBackRequested: event => {
        if (queueVisible && !wide) {
            event.accepted = true;
            queueVisible = false;
        }
    }

    header: Controls.Control {
        topPadding: SafeArea.margins.top + Kirigami.Units.smallSpacing
        bottomPadding: Kirigami.Units.smallSpacing
        horizontalPadding: Kirigami.Units.smallSpacing

        contentItem: RowLayout {
            Controls.ToolButton {
                icon.name: "go-down-symbolic"
                text: i18n("Minimize")
                display: Controls.AbstractButton.IconOnly
                onClicked: page.minimizeRequested()
                Controls.ToolTip.text: text
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            Kirigami.Heading {
                level: 2
                text: page.queueVisible && !page.wide ? i18n("Queue") : page.title
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Controls.ToolButton {
                icon.name: "view-media-playlist-symbolic"
                text: page.queueVisible ? i18n("Hide queue") : i18n("Show queue")
                display: Controls.AbstractButton.IconOnly
                checked: page.queueVisible
                // Not every style shows "checked" on a flat button.
                icon.color: checked ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                onClicked: page.queueVisible = !page.queueVisible
                Controls.ToolTip.text: text
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Kirigami.Units.largeSpacing

        RowLayout {
            spacing: Kirigami.Units.gridUnit
            Layout.fillWidth: true
            Layout.fillHeight: true

            Item {
                visible: !page.queueVisible || page.wide
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1

                Rectangle {
                    anchors.centerIn: parent
                    width: Math.min(parent.width, parent.height, Kirigami.Units.gridUnit * 26)
                    height: width
                    color: Kirigami.Theme.alternateBackgroundColor

                    Image {
                        anchors.fill: parent
                        source: App.coverAtSize(page.player.thumbnail, 960)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                }
            }

            Controls.ScrollView {
                visible: page.queueVisible
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1

                ListView {
                    id: queueList

                    function showCurrent() {
                        positionViewAtIndex(App.queuePosition, ListView.Center);
                    }

                    clip: true
                    model: App.queue
                    onVisibleChanged: Qt.callLater(showCurrent)
                    onHeightChanged: Qt.callLater(showCurrent) // the first layout

                    delegate: TrackDelegate {
                        listModel: App.queue
                        current: index === App.queuePosition
                    }
                }
            }
        }

        RowLayout {
            spacing: Kirigami.Units.smallSpacing

            ColumnLayout {
                spacing: 0

                Kirigami.Heading {
                    level: 1
                    text: page.player.title
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Controls.Label {
                    readonly property bool failed: page.player.state === Player.Error

                    text: failed ? page.player.errorString : page.player.artist
                    color: failed ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                    opacity: failed ? 1 : 0.7
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
            Controls.ToolButton {
                icon.name: App.currentIsFavorite ? "starred-symbolic" : "non-starred-symbolic"
                text: App.currentIsFavorite ? i18n("Remove from favorites") : i18n("Add to favorites")
                display: Controls.AbstractButton.IconOnly
                onClicked: App.toggleCurrentFavorite()
                Controls.ToolTip.text: text
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            Controls.ToolButton {
                icon.name: "media-playlist-append"
                text: i18n("Add to playlist…")
                display: Controls.AbstractButton.IconOnly
                onClicked: App.choosePlaylistForCurrent()
                Controls.ToolTip.text: text
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            // The album and artists of the track, when the service links them.
            Controls.ToolButton {
                id: linksButton
                icon.name: "overflow-menu"
                text: i18n("Go to album or artist")
                display: Controls.AbstractButton.IconOnly
                visible: App.currentTrackLinks.length > 0
                onClicked: linksMenu.popup(linksButton, 0, linksButton.height)
                Controls.ToolTip.text: text
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay

                Controls.Menu {
                    id: linksMenu

                    Instantiator {
                        model: App.currentTrackLinks
                        delegate: Controls.MenuItem {
                            required property var modelData
                            text: modelData.kind === "album" ? i18n("Go to album: %1", modelData.title)
                                                             : i18n("Go to artist: %1", modelData.title)
                            icon.name: modelData.kind === "album" ? "view-media-album-cover" : "view-media-artist"
                            onTriggered: App.catalogRequested(modelData.kind, modelData.itemId, modelData.title)
                        }
                        onObjectAdded: (index, object) => linksMenu.insertItem(index, object)
                        onObjectRemoved: (index, object) => linksMenu.removeItem(object)
                    }
                }
            }
        }

        ColumnLayout {
            spacing: 0

            Controls.Slider {
                id: slider

                from: 0
                to: Math.max(1, page.player.duration)
                enabled: page.player.duration > 0
                Accessible.name: i18n("Position")
                Layout.fillWidth: true

                // Seek once, on release: each seek makes the stream buffer again.
                onPressedChanged: if (!pressed) {
                    page.player.seek(value);
                }
                onMoved: if (!pressed) { // keyboard or wheel
                    page.player.seek(value);
                }

                Binding {
                    target: slider
                    property: "value"
                    value: page.player.position
                    when: !slider.pressed
                    restoreMode: Binding.RestoreNone
                }
            }
            RowLayout {
                Controls.Label {
                    text: page.formatTime(slider.pressed ? slider.value : page.player.position)
                    font: Kirigami.Theme.smallFont
                    Layout.fillWidth: true
                }
                Controls.Label {
                    text: page.formatTime(page.player.duration)
                    font: Kirigami.Theme.smallFont
                }
            }
        }

        RowLayout {
            spacing: Kirigami.Units.largeSpacing
            Layout.alignment: Qt.AlignHCenter

            Controls.ToolButton {
                icon.name: "media-playlist-shuffle"
                text: i18n("Shuffle")
                display: Controls.AbstractButton.IconOnly
                checked: App.shuffled
                // Not every style shows "checked" on a flat button.
                icon.color: checked ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                onClicked: App.shuffled = !App.shuffled
                Controls.ToolTip.text: text
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            Controls.ToolButton {
                icon.name: "media-skip-backward"
                icon.width: Kirigami.Units.iconSizes.medium
                icon.height: Kirigami.Units.iconSizes.medium
                text: i18n("Previous")
                display: Controls.AbstractButton.IconOnly
                onClicked: App.previous()
            }
            PlayPauseButton {
                iconSize: Kirigami.Units.iconSizes.large
            }
            Controls.ToolButton {
                icon.name: "media-skip-forward"
                icon.width: Kirigami.Units.iconSizes.medium
                icon.height: Kirigami.Units.iconSizes.medium
                text: i18n("Next")
                display: Controls.AbstractButton.IconOnly
                enabled: App.hasNext
                onClicked: App.next()
            }
            Controls.ToolButton {
                icon.name: "media-playlist-repeat-song"
                text: i18n("Repeat track")
                display: Controls.AbstractButton.IconOnly
                checked: App.repeatTrack
                // Not every style shows "checked" on a flat button.
                icon.color: checked ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                onClicked: App.repeatTrack = !App.repeatTrack
                Controls.ToolTip.text: text
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
        }
    }
}
