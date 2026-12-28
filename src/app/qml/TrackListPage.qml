// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// A page that lists a TrackListModel (favourites, history...), with actions to
// play it all. Pages built on it may add actions of their own.
Kirigami.ScrollablePage {
    id: page

    required property TrackListModel tracks
    property string emptyText
    //! Shown after the count and length, e.g. how much is downloaded.
    property string status
    //! Rows offer to be taken off the list; the page asks with removeRequested().
    property bool removable: false
    //! Rows can be dragged elsewhere: moveRequested() as they go, moveFinished()
    //! when let go.
    property bool reorderable: false

    //! For lists that come from the service: loading, or why that failed.
    property bool busy: false
    property string errorString

    signal removeRequested(int row)
    signal moveRequested(int from, int to)
    signal moveFinished()
    //! The error's "Try again".
    signal retryRequested()

    property string emptyIcon: "media-playlist-append"

    function formatTotal(seconds) {
        const minutes = Math.round(seconds / 60);
        if (minutes < 60) {
            return i18np("%1 minute", "%1 minutes", minutes);
        }
        return i18n("%1 h %2 min", Math.floor(minutes / 60), minutes % 60);
    }

    //! Actions of a page built on this one, after Play and Shuffle. (Setting
    //! `actions` instead replaces those two.)
    property list<Kirigami.Action> extraActions

    Kirigami.Action {
        id: playAction
        text: i18n("Play")
        icon.name: "media-playback-start"
        enabled: page.tracks.count > 0
        onTriggered: App.playAll(page.tracks, false)
    }
    Kirigami.Action {
        id: shuffleAction
        text: i18n("Shuffle")
        icon.name: "media-playlist-shuffle"
        enabled: page.tracks.count > 1
        onTriggered: App.playAll(page.tracks, true)
    }

    actions: [playAction, shuffleAction].concat(Array.from(page.extraActions))

    ListView {
        id: list
        model: page.tracks

        // Always there, empty with no rows: a header that grows once rows arrive
        // (from the service) is left scrolled out of view by the ListView.
        header: Controls.Label {
            textFormat: Text.PlainText
            width: ListView.view.width
            padding: Kirigami.Units.largeSpacing
            opacity: 0.7
            text: page.tracks.count === 0 ? ""
                : [i18np("%1 song", "%1 songs", page.tracks.count),
                   page.tracks.totalDuration > 0 ? page.formatTotal(page.tracks.totalDuration) : "",
                   page.status].filter(part => part.length > 0).join(" · ")
        }

        // The row inside a slot: dragging lifts the row out of it.
        delegate: Item {
            id: slot

            required property int index
            required property string videoId
            required property string title
            required property string artists
            required property string album
            required property int duration
            required property url thumbnail
            required property bool favorite

            width: ListView.view.width
            height: row.height

            TrackDelegate {
                id: row
                width: slot.width
                listModel: page.tracks
                index: slot.index
                videoId: slot.videoId
                title: slot.title
                artists: slot.artists
                album: slot.album
                duration: slot.duration
                thumbnail: slot.thumbnail
                favorite: slot.favorite
                removable: page.removable
                reorderable: page.reorderable
                listView: list
                onRemoveRequested: page.removeRequested(slot.index)
                onMoveRequested: (from, to) => page.moveRequested(from, to)
                onMoveFinished: page.moveFinished()
            }
        }

        // Rows come and go one at a time (favourite toggled, undo): animate that
        // instead of jumping.
        add: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Kirigami.Units.longDuration }
        }
        remove: Transition {
            NumberAnimation { property: "opacity"; to: 0; duration: Kirigami.Units.longDuration }
        }
        move: Transition {
            NumberAnimation { property: "y"; duration: Kirigami.Units.longDuration; easing.type: Easing.InOutCubic }
        }
        moveDisplaced: Transition {
            NumberAnimation { property: "y"; duration: Kirigami.Units.longDuration; easing.type: Easing.InOutCubic }
        }
        displaced: Transition {
            NumberAnimation { property: "y"; duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic }
        }

        Controls.BusyIndicator {
            anchors.centerIn: parent
            running: page.busy
            visible: running
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0 && !page.busy
            icon.name: page.errorString ? "dialog-error" : page.emptyIcon
            text: page.errorString ? i18n("The songs could not be loaded") : page.emptyText
            explanation: App.plain(page.errorString)
            helpfulAction: page.errorString ? retryAction : null

            Kirigami.Action {
                id: retryAction
                text: i18n("Try again")
                icon.name: "view-refresh"
                onTriggered: page.retryRequested()
            }
        }
    }
}
