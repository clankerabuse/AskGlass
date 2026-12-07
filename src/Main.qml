import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import Qt.labs.platform as Platform

Item {
    id: root

    Platform.SystemTrayIcon {
        id: tray
        visible: true
        icon.name: "glassask"
        tooltip: qsTr("GlassAsk")
        menu: Platform.Menu {
            Platform.MenuItem {
                text: qsTr("Circle to ask")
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

    Connections {
        target: backend
        function onErrorChanged() {
            // Capture failures leave the overlay hidden; without this the hotkey
            // would look like a no-op. Only notify errors raised outside a
            // running overlay (streaming errors are already shown in the panel).
            if (backend.error.length > 0 && !backend.overlayVisible)
                tray.showMessage(qsTr("GlassAsk"), backend.error,
                                 Platform.SystemTrayIcon.Warning, 6000)
        }
    }

    CircleOverlay {}
    SettingsWindow {}

    Shortcut {
        sequences: [StandardKey.Quit]
        onActivated: backend.requestQuit()
    }
}
