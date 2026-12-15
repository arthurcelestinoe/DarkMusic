import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// One row of a TrackListModel: click plays, the heart toggles the favourite.
Controls.ItemDelegate {
    id: delegate

    required property var listModel
    required property int index
    required property string title
    required property string artists
    required property string album
    required property int duration
    required property url thumbnail
    required property bool favorite

    width: ListView.view.width
    onClicked: App.play(listModel, index)

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        Image {
            source: delegate.thumbnail
            Layout.preferredWidth: Kirigami.Units.iconSizes.large
            Layout.preferredHeight: Kirigami.Units.iconSizes.large
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            Controls.Label {
                text: delegate.title
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Controls.Label {
                text: delegate.album ? delegate.artists + " · " + delegate.album : delegate.artists
                elide: Text.ElideRight
                opacity: 0.7
                Layout.fillWidth: true
            }
        }

        Controls.Label {
            text: Math.floor(delegate.duration / 60) + ":" + String(delegate.duration % 60).padStart(2, "0")
            opacity: 0.7
            visible: delegate.duration > 0
        }

        Controls.ToolButton {
            icon.name: delegate.favorite ? "starred-symbolic" : "non-starred-symbolic"
            onClicked: App.toggleFavorite(delegate.listModel, delegate.index)
            Controls.ToolTip.text: delegate.favorite ? i18n("Remove from favorites") : i18n("Add to favorites")
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
}
