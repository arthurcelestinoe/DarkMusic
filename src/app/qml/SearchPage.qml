// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import DarkMusic

// Songs, albums, artists or playlists, one tab each. A tab searches the current query when
// it is opened, so only what is looked at costs a request.
Kirigami.ScrollablePage {
    id: page

    //! The last query accepted.
    property string query
    readonly property var models: [App.search, App.albumSearch, App.artistSearch, App.playlistSearch]
    // tabs.onCurrentIndexChanged can run before this binding is updated: the
    // functions it calls index `models` themselves.
    readonly property var current: models[tabs.currentIndex]

    signal openRequested(string kind, string itemId, string title)

    title: i18n("Search")

    function searchCurrent() {
        const model = page.models[tabs.currentIndex];
        if (page.query && model.query !== page.query) {
            model.search(page.query);
        }
    }

    // Model and delegate change together: one tab's rows must never get the
    // other's model.
    function showTab() {
        list.model = null;
        list.delegate = tabs.currentIndex === 0 ? trackComponent : catalogComponent;
        list.model = page.models[tabs.currentIndex];
    }

    Component.onCompleted: showTab()

    header: Controls.Control {
        padding: Kirigami.Units.largeSpacing
        bottomPadding: 0

        contentItem: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing

            Kirigami.SearchField {
                id: searchField
                Layout.fillWidth: true
                placeholderText: i18n("Songs, albums, artists, playlists…")
                autoAccept: false
                // No auto-focus on phones: it pops the keyboard and makes Qt probe the
                // clipboard, which Android reports to the user as a paste.
                focus: !Kirigami.Settings.isMobile
                onAccepted: {
                    page.query = text;
                    page.current.search(text);
                    if (Kirigami.Settings.isMobile) {
                        // Put the results on screen instead of the keyboard.
                        focus = false;
                        Qt.inputMethod.hide();
                    }
                }
            }

            Controls.TabBar {
                id: tabs
                Layout.fillWidth: true

                onCurrentIndexChanged: {
                    page.showTab();
                    page.searchCurrent();
                }

                Controls.TabButton {
                    text: i18n("Songs")
                }
                Controls.TabButton {
                    text: i18n("Albums")
                }
                Controls.TabButton {
                    text: i18n("Artists")
                }
                Controls.TabButton {
                    text: i18n("Playlists")
                }
            }
        }
    }

    Component {
        id: trackComponent
        TrackDelegate {
            listModel: App.search
        }
    }

    Component {
        id: catalogComponent
        CatalogDelegate {
            onOpenRequested: (kind, itemId, title) => page.openRequested(kind, itemId, title)
        }
    }

    ListView {
        id: list

        Controls.BusyIndicator {
            anchors.centerIn: parent
            running: page.current.busy
            visible: running
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0 && !page.current.busy
            icon.name: page.current.errorString ? "dialog-error" : "search"
            text: page.current.errorString ? i18n("Search failed")
                : page.current.query ? i18n("Nothing found")
                : i18n("Search for something to play")
            explanation: App.plain(page.current.errorString)
        }
    }
}
