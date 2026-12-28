// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// The player in brief, below every page. The cover and the title open the
// now-playing page, which has the rest.
Controls.ToolBar {
    id: bar

    readonly property Player player: App.player
    //! Room for the system navigation bar below the controls; the bar's
    //! background extends behind it.
    property real systemBarHeight: 0

    signal expandRequested()

    bottomPadding: padding + systemBarHeight

    contentItem: RowLayout {
        spacing: Kirigami.Units.smallSpacing

        Controls.ItemDelegate {
            padding: Kirigami.Units.smallSpacing
            onClicked: bar.expandRequested()
            Accessible.name: i18n("Now playing: %1", bar.player.title)
            Layout.fillWidth: true

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                Image {
                    source: bar.player.thumbnail
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    Layout.preferredWidth: Kirigami.Units.iconSizes.large
                    Layout.preferredHeight: Kirigami.Units.iconSizes.large
                }
                ColumnLayout {
                    spacing: 0
                    Layout.fillWidth: true

                    Controls.Label {
                        textFormat: Text.PlainText
                        text: bar.player.title
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Controls.Label {
                        textFormat: Text.PlainText
                        readonly property bool failed: bar.player.state === Player.Error

                        text: failed ? bar.player.errorString : bar.player.artist
                        color: failed ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                        opacity: failed ? 1 : 0.7
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }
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
        Controls.ToolButton {
            icon.name: "media-skip-backward"
            text: i18n("Previous")
            display: Controls.AbstractButton.IconOnly
            onClicked: App.previous()
            Controls.ToolTip.text: text
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
        PlayPauseButton {
            iconSize: Kirigami.Units.iconSizes.smallMedium
        }
        Controls.ToolButton {
            icon.name: "media-skip-forward"
            text: i18n("Next")
            display: Controls.AbstractButton.IconOnly
            enabled: App.hasNext
            onClicked: App.next()
            Controls.ToolTip.text: text
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
        // Phones are short on width; there, stopping is rarely wanted.
        Controls.ToolButton {
            icon.name: "media-playback-stop"
            text: i18n("Stop")
            display: Controls.AbstractButton.IconOnly
            visible: !Kirigami.Settings.isMobile
            onClicked: bar.player.stop()
            Controls.ToolTip.text: text
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
}
