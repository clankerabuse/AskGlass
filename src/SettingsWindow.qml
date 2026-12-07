import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Window {
    id: settingsWin
    width: 480
    height: 560
    minimumWidth: 400
    minimumHeight: 420
    visible: false
    title: qsTr("AskGlass Settings")
    color: "#F2F2F7"
    // Layer-shell surfaces are frameless by nature; decorations and
    // stay-on-top hints never apply (the layer does the stacking).
    flags: Qt.Dialog | Qt.FramelessWindowHint

    Material.theme: Material.Light
    Material.accent: theme.accent
    Material.roundedScale: Math.max(theme.radius, 12)

    Connections {
        target: backend
        function onSettingsChanged() {
            if (backend.settingsVisible) {
                // A plain dialog can never render above the fullscreen
                // layer-shell overlay, so this window is configured as a
                // LayerOverlay surface itself; mapping after the overlay
                // stacks it on top, on the same monitor as the glass.
                backend.configureSettingsWindow(settingsWin, backend.overlayScreen)
                settingsWin.show()
                settingsWin.raise()
                settingsWin.requestActivate()
                backend.refreshModels()
            } else if (settingsWin.visible) {
                settingsWin.hide()
            }
        }
    }

    onClosing: (close) => {
        close.accepted = false
        backend.settingsVisible = false
    }

    Shortcut {
        sequence: "Escape"
        context: Qt.WindowShortcut
        onActivated: backend.settingsVisible = false
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#FFF7F8FA" }
            GradientStop { position: 1.0; color: "#FFE8EBEF" }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            Label {
                text: qsTr("AskGlass")
                font.weight: Font.DemiBold
                font.pixelSize: 22
                color: "#1C1C1E"
                Layout.fillWidth: true
            }
            ToolButton {
                text: "✕"
                onClicked: backend.settingsVisible = false
                contentItem: Text {
                    text: parent.text
                    color: "#3A3A3C"
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 14
                    color: parent.hovered ? "#33FFFFFF" : "transparent"
                }
            }
        }

        Label {
            text: backend.error
            color: "#C62828"
            visible: backend.error.length > 0
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            font.pixelSize: 13
        }

        // Scroll the settings body so the Done button stays visible on short
        // layer-shell surfaces.
        ScrollView {
            id: settingsScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                width: settingsScroll.availableWidth
                height: implicitHeight
                spacing: 14

                Label {
                    text: qsTr("Provider")
                    color: "#6C6C70"
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }
                ComboBox {
                    id: providerBox
                    Layout.fillWidth: true
                    model: backend.providerOptions
                    textRole: "label"
                    valueRole: "id"
                    Component.onCompleted: currentIndex = Math.max(0, indexOfValue(backend.provider))
                    onActivated: backend.provider = currentValue
                    Connections {
                        target: backend
                        function onSettingsChanged() {
                            const idx = providerBox.indexOfValue(backend.provider)
                            if (idx >= 0)
                                providerBox.currentIndex = idx
                        }
                    }
                }

                RowLayout {
                    visible: backend.supportsOAuth
                    Layout.fillWidth: true
                    Button {
                        text: qsTr("Sign in with ChatGPT")
                        enabled: !backend.signingIn
                        onClicked: backend.signInWithProvider()
                    }
                    Label {
                        text: backend.signingIn ? qsTr("Waiting for browser…")
                              : (backend.accountLabel.length ? backend.accountLabel
                                 : (backend.keySet && backend.authMode === "oauth" ? qsTr("Signed in") : ""))
                        color: theme.accent
                        Layout.fillWidth: true
                    }
                }

                Label {
                    visible: backend.provider === "opencode"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: "#6C6C70"
                    font.pixelSize: 12
                    text: qsTr("Uses your existing OpenCode CLI login automatically. A saved key is used as fallback.")
                }

                Label {
                    text: qsTr("Or paste an API key")
                    color: "#6C6C70"
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }
                TextField {
                    id: keyField
                    Layout.fillWidth: true
                    echoMode: TextInput.Password
                    placeholderText: backend.keySet && backend.authMode === "apikey"
                                     ? qsTr("API key saved — paste to replace")
                                     : qsTr("Paste API key")
                }

                RowLayout {
                    Button {
                        text: qsTr("Save key")
                        onClicked: {
                            backend.saveApiKey(keyField.text)
                            keyField.text = ""
                            backend.refreshModels()
                        }
                    }
                    Button {
                        text: qsTr("Sign out / clear")
                        enabled: backend.keySet
                        onClicked: backend.clearApiKey()
                    }
                    Label {
                        text: backend.keySet
                              ? (backend.authMode === "oauth" ? qsTr("Connected") : qsTr("Key on file"))
                              : (backend.provider === "opencode" ? qsTr("Uses OpenCode CLI login") : qsTr("Not connected"))
                        color: backend.keySet ? theme.accent : "#8E8E93"
                    }
                }

                TextField {
                    visible: backend.provider === "custom"
                    Layout.fillWidth: true
                    text: backend.customBaseUrl
                    placeholderText: qsTr("Base URL (OpenAI-compatible)")
                    onEditingFinished: backend.customBaseUrl = text
                }

                Label {
                    text: qsTr("Model")
                    color: "#6C6C70"
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }
                RowLayout {
                    Layout.fillWidth: true
                    ComboBox {
                        id: modelBox
                        Layout.fillWidth: true
                        model: backend.models
                        editable: true
                        onActivated: backend.model = editText.length ? editText : currentText
                        onAccepted: backend.model = editText
                        Component.onCompleted: {
                            if (backend.model.length)
                                editText = backend.model
                        }
                        Connections {
                            target: backend
                            function onModelsChanged() {
                                if (backend.model.length)
                                    modelBox.editText = backend.model
                            }
                            function onSettingsChanged() {
                                if (backend.model.length)
                                    modelBox.editText = backend.model
                            }
                        }
                    }
                    Button {
                        text: qsTr("Refresh")
                        onClicked: {
                            if (modelBox.editText.length)
                                backend.model = modelBox.editText
                            backend.refreshModels()
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: "#8E8E93"
                    font.pixelSize: 12
                    text: qsTr("Default bind: Super+Shift+Print. Keys stay in the Secret Service; screenshots stay in memory until you ask.")
                }
            }
        }

        Button {
            Layout.alignment: Qt.AlignRight
            text: qsTr("Done")
            implicitHeight: 40
            implicitWidth: 96
            onClicked: {
                if (modelBox.editText.length)
                    backend.model = modelBox.editText
                backend.savePreferences()
                backend.settingsVisible = false
            }
            contentItem: Text {
                text: parent.text
                color: "#FFFFFF"
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                radius: 14
                color: parent.down ? Qt.darker(theme.accent, 1.12) : theme.accent
            }
        }
    }
}
