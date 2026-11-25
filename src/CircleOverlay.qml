import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Window {
    id: overlay
    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"
    visible: false
    title: "glassask"
    width: Screen.width
    height: Screen.height

    property real tipX: width / 2
    property real tipY: height / 2

    function grabKeys() {
        overlay.requestActivate()
        keyScope.forceActiveFocus()
    }

    Connections {
        target: backend
        function onOverlayChanged() {
            if (backend.overlayVisible) {
                backend.configureOverlayWindow(overlay)
                overlay.show()
                overlay.raise()
                Qt.callLater(overlay.grabKeys)
            } else {
                overlay.hide()
            }
        }
        function onSettingsChanged() {
            if (backend.overlayVisible) {
                backend.configureOverlayWindow(overlay, !backend.settingsVisible)
                if (!backend.settingsVisible)
                    Qt.callLater(overlay.grabKeys)
            }
        }
        function onSelectionChanged() {
            if (backend.hasPreview)
                askField.forceActiveFocus()
            else if (backend.overlayVisible)
                Qt.callLater(overlay.grabKeys)
        }
        function onCapturingChanged() {
            if (backend.overlayVisible && !backend.capturing && !backend.hasPreview)
                Qt.callLater(overlay.grabKeys)
        }
    }

    // Window-level Escape — always kills the overlay dead, even if a field ate focus.
    Shortcut {
        sequence: "Escape"
        enabled: overlay.visible && backend.overlayVisible
        context: Qt.WindowShortcut
        onActivated: backend.dismiss()
    }

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    component IconButton: Item {
        id: ibtn
        property string kind: "close" // close | recircle | settings | copy
        property bool primary: false
        signal clicked()

        width: 36
        height: 36
        opacity: enabled ? 1 : 0.4

        readonly property url iconSource: {
            if (kind === "close") return "qrc:/icons/close.svg"
            if (kind === "recircle") return "qrc:/icons/recircle.svg"
            if (kind === "settings") return "qrc:/icons/settings.svg"
            if (kind === "copy") return "qrc:/icons/copy.svg"
            return ""
        }

        Rectangle {
            anchors.fill: parent
            radius: 11
            color: {
                if (ibtn.primary)
                    return area.pressed ? "#55FFFFFF" : (area.containsMouse ? "#44FFFFFF" : "#33FFFFFF")
                return area.pressed ? "#33FFFFFF" : (area.containsMouse ? "#28FFFFFF" : "#18FFFFFF")
            }
        }

        Image {
            anchors.centerIn: parent
            width: 20
            height: 20
            source: ibtn.iconSource
            sourceSize.width: 40
            sourceSize.height: 40
            smooth: true
            asynchronous: false
            fillMode: Image.PreserveAspectFit
        }

        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: ibtn.clicked()
        }
    }

    component QuietButton: Button {
        id: qbtn
        property bool primary: false
        flat: true
        leftPadding: primary ? 14 : 10
        rightPadding: primary ? 14 : 10
        topPadding: 0
        bottomPadding: 0
        implicitHeight: 34
        implicitWidth: Math.max(primary ? 56 : 48, contentItem.implicitWidth + leftPadding + rightPadding)
        contentItem: Text {
            text: qbtn.text
            color: "#F2F2F7"
            font.pixelSize: 13
            font.weight: qbtn.primary ? Font.DemiBold : Font.Medium
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 10
            color: {
                if (qbtn.primary)
                    return qbtn.down ? "#55FFFFFF" : (qbtn.hovered ? "#44FFFFFF" : "#33FFFFFF")
                return qbtn.down ? "#33FFFFFF" : (qbtn.hovered ? "#28FFFFFF" : "#18FFFFFF")
            }
        }
    }

    Item {
        id: keyScope
        anchors.fill: parent
        focus: true
        activeFocusOnTab: true

        Keys.onEscapePressed: (event) => {
            backend.dismiss()
            event.accepted = true
        }
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Escape) {
                backend.dismiss()
                event.accepted = true
                return
            }
            if (event.key === Qt.Key_Question)
                backend.helpVisible = !backend.helpVisible
        }

        // Offscreen capture buffer for panel blur after the live circle snap.
        Image {
            id: captureBuffer
            x: 0
            y: 0
            width: overlay.width
            height: overlay.height
            z: 0
            source: backend.freezeUrl
            fillMode: Image.PreserveAspectCrop
            asynchronous: false
            cache: false
            smooth: true
            visible: backend.hasPreview && backend.freezeUrl.length > 0
            opacity: 0
            layer.enabled: true
        }

        // Input hit surface while live (no freeze dim).
        Rectangle {
            anchors.fill: parent
            color: "#01000000"
            z: 0
            visible: !backend.hasPreview
        }

        Canvas {
            id: strokeCanvas
            anchors.fill: parent
            z: 1
            visible: !backend.capturing && !backend.hasPreview
            antialiasing: true
            renderTarget: Canvas.FramebufferObject
            renderStrategy: Canvas.Cooperative

            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                ctx.clearRect(0, 0, width, height)
                const pts = backend.strokePoints
                if (pts.length < 2)
                    return

                const closed = !backend.drawing && pts.length >= 3
                ctx.lineJoin = "round"
                ctx.lineCap = "round"

                function strokePath(width, color) {
                    ctx.strokeStyle = color
                    ctx.lineWidth = width
                    ctx.setLineDash([])
                    ctx.beginPath()
                    ctx.moveTo(pts[0].x, pts[0].y)
                    for (let i = 1; i < pts.length; ++i)
                        ctx.lineTo(pts[i].x, pts[i].y)
                    if (closed)
                        ctx.closePath()
                    ctx.stroke()
                }

                strokePath(7, "rgba(0, 0, 0, 0.18)")
                strokePath(2.4, "rgba(0, 0, 0, 0.55)")

                if (closed) {
                    ctx.beginPath()
                    ctx.moveTo(pts[0].x, pts[0].y)
                    for (let i = 1; i < pts.length; ++i)
                        ctx.lineTo(pts[i].x, pts[i].y)
                    ctx.closePath()
                    ctx.fillStyle = "rgba(0, 0, 0, 0.05)"
                    ctx.fill()
                }
            }

            Connections {
                target: backend
                function onStrokeChanged() { strokeCanvas.requestPaint() }
            }
        }

        MouseArea {
            id: drawArea
            anchors.fill: parent
            z: 2
            acceptedButtons: Qt.LeftButton
            hoverEnabled: true
            cursorShape: Qt.CrossCursor
            propagateComposedEvents: true
            focus: false
            onPressed: (mouse) => {
                if (backend.streaming || backend.settingsVisible || backend.capturing)
                    return
                if (backend.hasPreview && panel.contains(panel.mapFromItem(drawArea, mouse.x, mouse.y))) {
                    mouse.accepted = false
                    return
                }
                backend.beginStroke(mouse.x, mouse.y)
            }
            onPositionChanged: (mouse) => {
                overlay.tipX = mouse.x
                overlay.tipY = mouse.y
                if (pressed && backend.drawing)
                    backend.addStrokePoint(mouse.x, mouse.y)
            }
            onReleased: {
                if (!backend.drawing)
                    return
                backend.endStroke(overlay.width, overlay.height)
            }
        }

        GlassChrome {
            id: tipBubble
            z: 3
            backdrop: null
            visible: backend.overlayVisible && !backend.hasPreview && !backend.settingsVisible && !backend.capturing
            width: tipRow.width + 22
            height: 32
            radius: 16
            shadowBlur: 18
            shadowY: 5
            x: Math.min(Math.max(12, overlay.tipX + 18), overlay.width - width - 12)
            y: Math.min(Math.max(12, overlay.tipY + 18), overlay.height - height - 12)

            Behavior on x { NumberAnimation { duration: 60; easing.type: Easing.OutCubic } }
            Behavior on y { NumberAnimation { duration: 60; easing.type: Easing.OutCubic } }

            Row {
                id: tipRow
                anchors.centerIn: parent
                spacing: 8

                Rectangle {
                    width: 6
                    height: 6
                    radius: 3
                    color: "#F2F2F7"
                    anchors.verticalCenter: parent.verticalCenter

                    SequentialAnimation on opacity {
                        loops: Animation.Infinite
                        running: tipBubble.visible && !backend.drawing
                        NumberAnimation { from: 0.95; to: 0.35; duration: 900; easing.type: Easing.InOutSine }
                        NumberAnimation { from: 0.35; to: 0.95; duration: 900; easing.type: Easing.InOutSine }
                    }
                }

                Text {
                    text: backend.drawing ? qsTr("Release to select")
                          : (backend.error.length ? backend.error : qsTr("Circle, or click an object…"))
                    color: "#F2F2F7"
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    style: Text.Outline
                    styleColor: "#66000000"
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }

        GlassChrome {
            id: panel
            z: 4
            backdrop: captureBuffer
            visible: backend.hasPreview
            x: backend.panelX
            y: backend.panelY
            width: 348
            height: panelCol.implicitHeight + 22
            radius: 18
            blurAmount: 1.0
            blurMax: 80
            shadowBlur: 36
            shadowY: 12

            scale: visible ? 1 : 0.96
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
            Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
                onPressed: (mouse) => { mouse.accepted = true }
            }

            ColumnLayout {
                id: panelCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Image {
                        Layout.preferredWidth: 88
                        Layout.preferredHeight: 64
                        source: backend.previewUrl
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: false
                        cache: false
                        smooth: true
                        layer.enabled: true
                        layer.smooth: true
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            text: qsTr("Ask about this")
                            color: "#F2F2F7"
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            style: Text.Outline
                            styleColor: "#66000000"
                            Layout.fillWidth: true
                        }
                        Label {
                            text: backend.model.length ? backend.model : backend.provider
                            color: "#CCE8E8ED"
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            style: Text.Outline
                            styleColor: "#55000000"
                            Layout.fillWidth: true
                        }
                    }

                    IconButton {
                        kind: "recircle"
                        enabled: !backend.streaming
                        onClicked: {
                            askField.text = ""
                            backend.clearStroke()
                        }
                    }
                    IconButton {
                        kind: "settings"
                        enabled: !backend.streaming
                        onClicked: backend.settingsVisible = true
                    }
                    IconButton {
                        kind: "close"
                        onClicked: backend.dismiss()
                    }
                }

                Label {
                    visible: backend.error.length > 0
                    text: backend.error
                    color: "#FFB4A8"
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    font.pixelSize: 11
                    style: Text.Outline
                    styleColor: "#66000000"
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    TextField {
                        id: askField
                        Layout.fillWidth: true
                        Layout.preferredHeight: 34
                        placeholderText: qsTr("Ask…")
                        enabled: !backend.streaming
                        color: "#F2F2F7"
                        placeholderTextColor: "#99E8E8ED"
                        font.pixelSize: 13
                        leftPadding: 12
                        rightPadding: 12
                        topPadding: 0
                        bottomPadding: 0
                        onAccepted: backend.submitAsk(text)
                        Keys.onEscapePressed: (event) => {
                            backend.dismiss()
                            event.accepted = true
                        }
                        background: Rectangle {
                            radius: 10
                            color: "#22FFFFFF"
                        }
                    }

                    QuietButton {
                        primary: true
                        text: backend.streaming ? qsTr("Stop") : qsTr("Ask")
                        onClicked: backend.streaming ? backend.cancelStream() : backend.submitAsk(askField.text)
                    }
                }

                RowLayout {
                    visible: backend.answer.length > 0
                    Layout.fillWidth: true
                    spacing: 8

                    ScrollView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(140, answerLabel.implicitHeight + 12)
                        clip: true
                        background: Rectangle {
                            radius: 10
                            color: "#14FFFFFF"
                        }
                        TextArea {
                            id: answerLabel
                            readOnly: true
                            wrapMode: TextEdit.Wrap
                            text: backend.answer
                            color: "#F2F2F7"
                            background: null
                            font.pixelSize: 12
                            padding: 8
                        }
                    }

                    IconButton {
                        kind: "copy"
                        Layout.alignment: Qt.AlignTop
                        onClicked: backend.copyAnswer()
                    }
                }
            }
        }

        GlassChrome {
            visible: backend.helpVisible
            z: 5
            backdrop: backend.hasPreview ? captureBuffer : null
            anchors.centerIn: parent
            width: 300
            height: helpCol.implicitHeight + 20
            radius: 16

            ColumnLayout {
                id: helpCol
                anchors.margins: 12
                anchors.fill: parent
                spacing: 4
                Label {
                    text: qsTr("Shortcuts")
                    font.weight: Font.DemiBold
                    color: "#F2F2F7"
                    font.pixelSize: 13
                    style: Text.Outline
                    styleColor: "#66000000"
                }
                Label { text: qsTr("Draw — circle, or click a window"); color: "#E8E8ED"; font.pixelSize: 12; style: Text.Outline; styleColor: "#55000000" }
                Label { text: qsTr("Enter — ask"); color: "#E8E8ED"; font.pixelSize: 12; style: Text.Outline; styleColor: "#55000000" }
                Label { text: qsTr("Esc — clear / dismiss"); color: "#E8E8ED"; font.pixelSize: 12; style: Text.Outline; styleColor: "#55000000" }
                Label { text: qsTr("? — toggle this help"); color: "#E8E8ED"; font.pixelSize: 12; style: Text.Outline; styleColor: "#55000000" }
            }
        }
    }
}
