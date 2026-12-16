import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

Controls.ToolBar {
    id: bar

    readonly property var player: App.player
    //! Room for the system navigation bar below the controls; the bar's
    //! background extends behind it.
    property real systemBarHeight: 0

    bottomPadding: padding + systemBarHeight

    function formatTime(ms) {
        const s = Math.floor(ms / 1000);
        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0");
    }

    contentItem: ColumnLayout {
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            visible: bar.player.state !== Player.Error

            Controls.Label {
                text: bar.formatTime(bar.player.position)
                font: Kirigami.Theme.smallFont
            }
            Controls.Slider {
                Layout.fillWidth: true
                from: 0
                to: Math.max(1, bar.player.duration)
                value: bar.player.position
                enabled: bar.player.duration > 0
                onMoved: bar.player.seek(value)
            }
            Controls.Label {
                text: bar.formatTime(bar.player.duration)
                font: Kirigami.Theme.smallFont
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing

            Image {
                source: bar.player.thumbnail
                Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                fillMode: Image.PreserveAspectCrop
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                Controls.Label {
                    text: bar.player.title
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Controls.Label {
                    text: bar.player.state === Player.Error ? bar.player.errorString : bar.player.artist
                    color: bar.player.state === Player.Error ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                    elide: Text.ElideRight
                    opacity: 0.7
                    Layout.fillWidth: true
                }
            }

            Controls.BusyIndicator {
                running: bar.player.state === Player.Loading
                visible: running
                Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                Layout.preferredWidth: Kirigami.Units.iconSizes.medium
            }

            Controls.ToolButton {
                icon.name: App.currentIsFavorite ? "starred-symbolic" : "non-starred-symbolic"
                onClicked: App.toggleCurrentFavorite()
            }
            Controls.ToolButton {
                icon.name: "media-playlist-append"
                onClicked: App.choosePlaylistForCurrent()
                Controls.ToolTip.text: i18n("Add to playlist…")
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            Controls.ToolButton {
                icon.name: "media-skip-backward"
                onClicked: App.previous()
                Controls.ToolTip.text: i18n("Previous")
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            Controls.ToolButton {
                icon.name: bar.player.state === Player.Playing ? "media-playback-pause" : "media-playback-start"
                enabled: bar.player.state === Player.Playing || bar.player.state === Player.Paused
                onClicked: bar.player.togglePause()
            }
            Controls.ToolButton {
                icon.name: "media-skip-forward"
                enabled: App.hasNext
                onClicked: App.next()
                Controls.ToolTip.text: i18n("Next")
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            // Phones are short on width; there, stopping is rarely wanted.
            Controls.ToolButton {
                icon.name: "media-playback-stop"
                visible: !Kirigami.Settings.isMobile
                onClicked: bar.player.stop()
            }
        }
    }
}
