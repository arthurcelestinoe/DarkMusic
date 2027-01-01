// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// The user's choices, which App.settings keeps. Main.qml opens the About page.
Kirigami.ScrollablePage {
    id: page

    signal aboutRequested()
    signal backupRequested()
    signal restoreRequested()

    title: i18n("Settings")

    Kirigami.FormLayout {
        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Playback")
        }

        Controls.ComboBox {
            Kirigami.FormData.label: i18n("Audio quality:")
            model: [i18n("High"), i18n("Low")]
            currentIndex: App.settings.lowAudioQuality ? 1 : 0
            onActivated: index => App.settings.lowAudioQuality = index === 1
        }
        Controls.Label {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.WordWrap
            font: Kirigami.Theme.smallFont
            opacity: 0.7
            text: i18n("Low uses about a third of the data. It applies to songs downloaded from now on: those already kept or offline stay as they are.")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Storage")
        }

        Controls.SpinBox {
            id: cacheTracks
            Kirigami.FormData.label: i18n("Songs kept after playing:")
            from: 0
            to: App.settings.maxAudioCacheTracks
            stepSize: 10
            editable: true
            value: App.settings.audioCacheTracks
            onValueModified: App.settings.audioCacheTracks = value
            Accessible.name: i18n("Songs kept after playing")
        }
        Controls.Label {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.WordWrap
            font: Kirigami.Theme.smallFont
            opacity: 0.7
            text: cacheTracks.value === 0
                ? i18n("Songs are not kept: playing one again downloads it again.")
                : i18np("The last song played is kept, so playing it again uses no data.",
                        "The last %1 songs played are kept, so playing them again uses no data.",
                        cacheTracks.value)
        }

        Controls.Switch {
            id: unmeteredOnly
            Kirigami.FormData.label: i18n("Offline playlists:")
            text: i18n("Download only on Wi-Fi")
            checked: App.settings.offlineUnmeteredOnly
            onToggled: App.settings.offlineUnmeteredOnly = checked
        }
        Controls.Label {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.WordWrap
            font: Kirigami.Theme.smallFont
            opacity: 0.7
            text: i18n("Not on mobile data, nor on other networks marked as metered. Songs played lately are still copied, since they are already on the device.")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Backup")
        }

        RowLayout {
            Kirigami.FormData.label: i18n("Your library:")
            Controls.Button {
                text: i18n("Back up…")
                icon.name: "document-export"
                onClicked: page.backupRequested()
            }
            Controls.Button {
                text: i18n("Restore…")
                icon.name: "document-import"
                onClicked: page.restoreRequested()
            }
        }
        Controls.Label {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.WordWrap
            font: Kirigami.Theme.smallFont
            opacity: 0.7
            text: i18n("Playlists, favorites, history and settings, in one file: to keep it safe, or take it to another device. The songs kept on this device are not in it; offline playlists download them again.")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("DarkMusic")
        }

        Controls.Button {
            text: i18n("About DarkMusic")
            icon.name: "help-about"
            onClicked: page.aboutRequested()
        }
    }
}
