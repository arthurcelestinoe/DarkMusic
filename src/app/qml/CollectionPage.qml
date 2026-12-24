// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import org.kde.kirigami as Kirigami

// Favourite artists or albums. Nothing can be favourited there yet,
// so for now this is only the empty state.
Kirigami.ScrollablePage {
    id: page

    required property string emptyText
    required property string emptyIcon

    ListView {
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            icon.name: page.emptyIcon
            text: page.emptyText
        }
    }
}
