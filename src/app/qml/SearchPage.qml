import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

Kirigami.ScrollablePage {
    id: page

    title: i18n("Search")

    header: Controls.Control {
        padding: Kirigami.Units.largeSpacing
        contentItem: Kirigami.SearchField {
            id: searchField
            placeholderText: i18n("Songs, artists…")
            autoAccept: false
            // No auto-focus on phones: it pops the keyboard and makes Qt probe the
            // clipboard, which Android reports to the user as a paste.
            focus: !Kirigami.Settings.isMobile
            onAccepted: {
                App.search.search(text);
                if (Kirigami.Settings.isMobile) {
                    // Put the results on screen instead of the keyboard.
                    focus = false;
                    Qt.inputMethod.hide();
                }
            }
        }
    }

    ListView {
        id: list
        model: App.search

        delegate: TrackDelegate {
            listModel: App.search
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
