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
    //! Rows offer to be taken off the list; the page asks with removeRequested().
    property bool removable: false

    //! For lists that come from the service: loading, or why that failed.
    property bool busy: false
    property string errorString

    signal removeRequested(int row)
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

    actions: [
        Kirigami.Action {
            text: i18n("Play")
            icon.name: "media-playback-start"
            enabled: page.tracks.count > 0
            onTriggered: App.playAll(page.tracks, false)
        },
        Kirigami.Action {
            text: i18n("Shuffle")
            icon.name: "media-playlist-shuffle"
            enabled: page.tracks.count > 1
            onTriggered: App.playAll(page.tracks, true)
        }
    ]

    ListView {
        id: list
        model: page.tracks

        // Always there, empty with no rows: a header that grows once rows arrive
        // (from the service) is left scrolled out of view by the ListView.
        header: Controls.Label {
            width: ListView.view.width
            padding: Kirigami.Units.largeSpacing
            opacity: 0.7
            text: page.tracks.count === 0 ? ""
                : page.tracks.totalDuration > 0
                ? i18np("%1 song", "%1 songs", page.tracks.count) + " · " + page.formatTotal(page.tracks.totalDuration)
                : i18np("%1 song", "%1 songs", page.tracks.count)
        }

        delegate: TrackDelegate {
            listModel: page.tracks
            removable: page.removable
            onRemoveRequested: page.removeRequested(index)
        }

        // Rows come and go one at a time (favourite toggled, undo): animate that
        // instead of jumping.
        add: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Kirigami.Units.longDuration }
        }
        remove: Transition {
            NumberAnimation { property: "opacity"; to: 0; duration: Kirigami.Units.longDuration }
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
            explanation: page.errorString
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
