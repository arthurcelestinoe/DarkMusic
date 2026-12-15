import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.darkmusic

Kirigami.ApplicationWindow {
    id: root

    title: i18n("DarkMusic")
    minimumWidth: Kirigami.Units.gridUnit * 20
    minimumHeight: Kirigami.Units.gridUnit * 24
    width: Kirigami.Units.gridUnit * 40
    height: Kirigami.Units.gridUnit * 36

    pageStack.initialPage: SearchPage {}

    footer: PlayerBar {
        visible: App.player.state !== Player.Idle
    }
}
