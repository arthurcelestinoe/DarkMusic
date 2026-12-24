// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Asks for a playlist name, to create or to rename one.
Kirigami.PromptDialog {
    id: dialog

    required property string acceptText

    signal nameAccepted(string name)

    function ask(initialName) {
        nameField.text = initialName;
        open();
    }

    function submit() {
        // Commit what an Android keyboard is still composing.
        Qt.inputMethod.commit();
        const name = nameField.text.trim();
        if (name.length > 0) {
            close();
            nameAccepted(name);
        }
    }

    onOpened: {
        nameField.forceActiveFocus();
        nameField.selectAll();
    }

    preferredWidth: Kirigami.Units.gridUnit * 16
    standardButtons: Kirigami.Dialog.Cancel
    customFooterActions: Kirigami.Action {
        text: dialog.acceptText
        // Preedit text counts: phone keyboards commit a word only at its end.
        enabled: (nameField.text + nameField.preeditText).trim().length > 0
        onTriggered: dialog.submit()
    }

    Controls.TextField {
        id: nameField
        Layout.fillWidth: true
        placeholderText: i18n("Name")
        maximumLength: 200
        onAccepted: dialog.submit()
    }
}
