// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// A shortcut card on the library page: icon over a label.
Kirigami.AbstractCard {
    id: tile

    required property string iconName
    required property string label

    Layout.fillWidth: true
    // Equal widths, whatever the label lengths.
    Layout.preferredWidth: 1
    showClickFeedback: true
    Accessible.name: label

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        Kirigami.Icon {
            source: tile.iconName
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Kirigami.Units.iconSizes.medium
            Layout.preferredHeight: Kirigami.Units.iconSizes.medium
        }
        Controls.Label {
            textFormat: Text.PlainText
            text: tile.label
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
    }
}
