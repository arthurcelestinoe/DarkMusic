import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import DarkMusic

// A page that just lists a TrackListModel (favourites, history...).
Kirigami.ScrollablePage {
    id: page

    required property TrackListModel tracks
    property string emptyText
    property string emptyIcon: "media-playlist-append"

    ListView {
        id: list
        model: page.tracks

        delegate: TrackDelegate {
            listModel: page.tracks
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
