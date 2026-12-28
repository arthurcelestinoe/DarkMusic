// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// The lyrics of the song playing. Synced ones follow the song, the line being
// sung in the middle, and a tap on a line goes there. Otherwise a tap asks to
// go back to the cover (closeRequested), as does the button in the header.
Item {
    id: view

    readonly property LyricsModel lyrics: App.lyrics
    readonly property bool synced: lyrics.synced

    signal closeRequested()

    // Over the placeholder, and plain lyrics (the list keeps taps from the view).
    TapHandler {
        onTapped: view.closeRequested()
    }
    TapHandler {
        parent: list
        enabled: !view.synced
        onTapped: view.closeRequested()
    }

    ListView {
        id: list

        //! Scrolled by hand: leave it there a moment before following again.
        property bool following: true

        anchors.fill: parent
        visible: view.lyrics.status === LyricsModel.Ready
        clip: true
        model: view.lyrics
        Binding on currentIndex {
            value: view.lyrics.currentLine
            when: list.following
            restoreMode: Binding.RestoreNone
        }
        // The line sung stays in the middle; the rest scrolls past it.
        highlightRangeMode: view.synced ? ListView.ApplyRange : ListView.NoHighlightRange
        preferredHighlightBegin: height / 2 - Kirigami.Units.gridUnit * 2
        preferredHighlightEnd: height / 2 + Kirigami.Units.gridUnit * 2
        highlightMoveDuration: Kirigami.Units.longDuration * 2
        // Room to bring the first and last lines to the middle.
        header: Item {
            width: ListView.view.width
            height: view.synced ? list.height / 2 - Kirigami.Units.gridUnit * 2 : 0
        }
        footer: Controls.Label {
            textFormat: Text.PlainText
            width: ListView.view.width
            topPadding: Kirigami.Units.gridUnit
            bottomPadding: view.synced ? list.height / 2 : Kirigami.Units.gridUnit
            horizontalAlignment: Text.AlignHCenter
            text: view.lyrics.source
            font: Kirigami.Theme.smallFont
            opacity: 0.6
        }

        onMovementStarted: {
            following = false;
            followAgain.stop();
        }
        onMovementEnded: followAgain.restart()

        Timer {
            id: followAgain
            interval: 4000
            onTriggered: list.following = true
        }

        delegate: Controls.Label {
            textFormat: Text.PlainText
            id: lyricLine

            required property int index
            required property string line
            required property real time
            readonly property bool sung: index === view.lyrics.currentLine

            width: ListView.view.width
            topPadding: Kirigami.Units.smallSpacing
            bottomPadding: Kirigami.Units.smallSpacing
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            // An empty line in synced lyrics is a pause: shown as one.
            text: view.synced && lyricLine.line.length === 0 ? "♪" : lyricLine.line
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * (view.synced ? 1.3 : 1.1)
            font.bold: sung
            color: sung ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
            opacity: !view.synced || sung ? 1 : 0.6

            Behavior on opacity {
                NumberAnimation { duration: Kirigami.Units.shortDuration }
            }

            TapHandler {
                enabled: view.synced
                onTapped: {
                    App.player.seek(lyricLine.time);
                    list.following = true;
                }
            }
        }
    }

    Controls.BusyIndicator {
        anchors.centerIn: parent
        running: view.lyrics.status === LyricsModel.Loading
        visible: running
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 2
        visible: view.lyrics.status === LyricsModel.Unavailable || view.lyrics.status === LyricsModel.Instrumental
                 || view.lyrics.status === LyricsModel.Failed
        icon.name: view.lyrics.status === LyricsModel.Failed ? "dialog-error" : "view-media-lyrics"
        text: view.lyrics.status === LyricsModel.Instrumental ? i18n("Instrumental")
            : view.lyrics.status === LyricsModel.Failed ? i18n("The lyrics could not be loaded")
            : i18n("No lyrics for this song")
        helpfulAction: view.lyrics.status === LyricsModel.Failed ? retryAction : null

        Kirigami.Action {
            id: retryAction
            text: i18n("Try again")
            icon.name: "view-refresh"
            onTriggered: view.lyrics.retry()
        }
    }
}
