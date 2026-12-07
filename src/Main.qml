import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import Qt.labs.platform as Platform

Item {
    id: root

    Platform.SystemTrayIcon {
        visible: true
        icon.name: "askglass"
        tooltip: qsTr("AskGlass — extract text & search images")
        menu: Platform.Menu {
            Platform.MenuItem {
                text: qsTr("Box to search")
                onTriggered: backend.startCircle()
            }
            Platform.MenuItem {
                text: qsTr("Settings")
                onTriggered: backend.settingsVisible = true
            }
            Platform.MenuSeparator {}
            Platform.MenuItem {
                text: qsTr("Quit")
                onTriggered: backend.requestQuit()
            }
        }
        onActivated: (reason) => {
            if (reason === Platform.SystemTrayIcon.Trigger)
                backend.startCircle()
        }
    }

    CircleOverlay {}
    SettingsWindow {}

    Shortcut {
        sequences: [StandardKey.Quit]
        onActivated: backend.requestQuit()
    }
}
