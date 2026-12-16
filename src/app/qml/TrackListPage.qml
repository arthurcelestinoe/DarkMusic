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

    signal removeRequested(int row)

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

        header: Controls.Label {
            width: ListView.view.width
            visible: page.tracks.count > 0
            height: page.tracks.count > 0 ? implicitHeight : 0
            padding: Kirigami.Units.largeSpacing
            opacity: 0.7
            text: page.tracks.totalDuration > 0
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

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0
            icon.name: page.emptyIcon
            text: page.emptyText
        }
    }
}
