import QtQuick
import org.kde.kirigami as Kirigami

// Favourite artists, albums or playlists. Nothing can be favourited there yet,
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
