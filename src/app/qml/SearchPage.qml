import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.darkmusic

Kirigami.ScrollablePage {
    id: page

    title: i18n("Search")

    header: Controls.Control {
        padding: Kirigami.Units.largeSpacing
        contentItem: Kirigami.SearchField {
            id: searchField
            placeholderText: i18n("Songs, artists…")
            autoAccept: false
            focus: true
            onAccepted: App.search.search(text)
        }
    }

    ListView {
        id: list
        model: App.search

        delegate: Controls.ItemDelegate {
            id: delegate

            required property int index
            required property string title
            required property string artists
            required property string album
            required property int duration
            required property url thumbnail

            width: ListView.view.width
            onClicked: App.playSearchResult(index)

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
            }
        }

        Controls.BusyIndicator {
            anchors.centerIn: parent
            running: App.search.busy
            visible: running
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0 && !App.search.busy
            icon.name: App.search.errorString ? "dialog-error" : "search"
            text: App.search.errorString ? i18n("Search failed") : i18n("Search for something to play")
            explanation: App.search.errorString
        }
    }
}
