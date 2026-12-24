// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import DarkMusic

// Play or pause, or a spinner in the same place while the track loads.
Controls.ToolButton {
    id: button

    property real iconSize: Kirigami.Units.iconSizes.medium
    readonly property bool loading: App.player.state === Player.Loading

    icon.name: loading ? "" : App.player.state === Player.Playing ? "media-playback-pause" : "media-playback-start"
    icon.width: iconSize
    icon.height: iconSize
    text: App.player.state === Player.Playing ? i18n("Pause") : i18n("Play")
    display: Controls.AbstractButton.IconOnly
    enabled: !loading
    onClicked: App.playPause()

    // Keeps its size without an icon, so the neighbours stay put.
    implicitWidth: iconSize + leftPadding + rightPadding
    implicitHeight: iconSize + topPadding + bottomPadding

    Controls.BusyIndicator {
        anchors.centerIn: parent
        width: button.iconSize
        height: button.iconSize
        running: button.loading
        visible: running
    }
}
