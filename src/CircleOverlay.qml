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
    property bool previewExpanded: false
    property real panelLocalX: 80
    property real panelLocalY: 80
    property real panelLocalW: 360
    property real panelLocalH: 128
    property bool panelInteracting: false
    readonly property real compactPanelH: 128
    readonly property real chatPanelH: 300
    readonly property bool selectingMode: backend.overlayVisible && !backend.hasPreview

    function grabKeys() {
        overlay.requestActivate()
        keyScope.forceActiveFocus()
    }

    function handleEscape() {
        if (previewExpanded) {
            previewExpanded = false
            syncInputRegion()
            return
        }
        backend.dismiss()
    }

    function syncInputRegion() {
        if (!backend.overlayVisible) {
            backend.setOverlayInputRegion(overlay, false)
            return
        }
        if (previewExpanded) {
            backend.setOverlayInputRegion(overlay, false) // full screen for lightbox
            return
        }
        if (backend.hasPreview) {
            backend.configureOverlayWindow(overlay, false) // on-demand keyboard; desktop usable
            // During drag/resize, keep a padded hit region so the pointer isn't clipped mid-gesture.
            if (panelInteracting) {
                const pad = 80
                backend.setOverlayInputRegion(overlay, true,
                                             panelLocalX - pad, panelLocalY - pad,
                                             panelLocalW + pad * 2, panelLocalH + pad * 2)
            } else {
                backend.setOverlayInputRegion(overlay, true, panelLocalX, panelLocalY, panelLocalW, panelLocalH)
            }
        } else {
            backend.configureOverlayWindow(overlay, true)
            backend.setOverlayInputRegion(overlay, false)
        }
    }

    function syncPanelFromBackend() {
        panelLocalX = backend.panelX
        panelLocalY = backend.panelY
        panelLocalW = backend.chatOpen ? 400 : 360
        panelLocalH = backend.chatOpen ? chatPanelH : compactPanelH
        // Keep on-screen.
        panelLocalX = Math.min(Math.max(8, panelLocalX), overlay.width - panelLocalW - 8)
        panelLocalY = Math.min(Math.max(8, panelLocalY), overlay.height - panelLocalH - 8)
        syncInputRegion()
    }

    Connections {
        target: backend
        function onOverlayChanged() {
            if (backend.overlayVisible) {
                backend.configureOverlayWindow(overlay)
                overlay.show()
                overlay.raise()
                Qt.callLater(overlay.grabKeys)
                Qt.callLater(overlay.syncInputRegion)
            } else {
                previewExpanded = false
                backend.setOverlayInputRegion(overlay, false)
                overlay.hide()
            }
        }
        function onSettingsChanged() {
            if (backend.overlayVisible) {
                backend.configureOverlayWindow(overlay, !backend.settingsVisible && !backend.hasPreview)
                if (!backend.settingsVisible)
                    Qt.callLater(overlay.grabKeys)
                Qt.callLater(overlay.syncInputRegion)
            }
        }
        function onSelectionChanged() {
            if (!backend.hasPreview) {
                previewExpanded = false
                panelLocalW = 360
                panelLocalH = compactPanelH
            } else {
                syncPanelFromBackend()
                askField.forceActiveFocus()
            }
            Qt.callLater(overlay.syncInputRegion)
            if (!backend.hasPreview && backend.overlayVisible)
                Qt.callLater(overlay.grabKeys)
        }
        function onChatChanged() {
            if (!backend.hasPreview)
                return
            if (backend.chatOpen) {
                panelLocalW = Math.max(panelLocalW, 400)
                panelLocalH = Math.max(panelLocalH, chatPanelH)
                panelLocalX = Math.min(panelLocalX, overlay.width - panelLocalW - 8)
                panelLocalY = Math.min(panelLocalY, overlay.height - panelLocalH - 8)
            }
            Qt.callLater(overlay.syncInputRegion)
        }
        function onCapturingChanged() {
            if (backend.overlayVisible && !backend.capturing && !backend.hasPreview)
                Qt.callLater(overlay.grabKeys)
        }
    }

    // Window-level Escape — collapse expanded preview first, then kill overlay.
    Shortcut {
        sequence: "Escape"
        enabled: overlay.visible && backend.overlayVisible
        context: Qt.WindowShortcut
        onActivated: overlay.handleEscape()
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
            overlay.handleEscape()
            event.accepted = true
        }
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Escape) {
                overlay.handleEscape()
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
            visible: overlay.selectingMode && !backend.capturing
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
            enabled: overlay.selectingMode && !backend.capturing && !backend.settingsVisible
            acceptedButtons: Qt.LeftButton
            hoverEnabled: overlay.selectingMode
            cursorShape: overlay.selectingMode ? Qt.CrossCursor : Qt.ArrowCursor
            propagateComposedEvents: true
            focus: false
            onPressed: (mouse) => {
                if (!overlay.selectingMode || backend.streaming || backend.capturing)
                    return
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
                          : (backend.error.length ? backend.error : qsTr("Roughly circle or click an image…"))
                    color: "#F2F2F7"
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    style: Text.Outline
                    styleColor: "#66000000"
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }

        // Mouse-following loader while screenshot + detection run.
        GlassChrome {
            id: loadingBubble
            z: 3
            backdrop: null
            visible: backend.overlayVisible && backend.capturing && !backend.settingsVisible
            width: loadingRow.width + 22
            height: 32
            radius: 16
            shadowBlur: 18
            shadowY: 5
            x: Math.min(Math.max(12, overlay.tipX + 18), overlay.width - width - 12)
            y: Math.min(Math.max(12, overlay.tipY + 18), overlay.height - height - 12)

            Behavior on x { NumberAnimation { duration: 50; easing.type: Easing.OutCubic } }
            Behavior on y { NumberAnimation { duration: 50; easing.type: Easing.OutCubic } }

            Row {
                id: loadingRow
                anchors.centerIn: parent
                spacing: 8

                Item {
                    width: 14
                    height: 14
                    anchors.verticalCenter: parent.verticalCenter

                    Rectangle {
                        id: spinner
                        anchors.fill: parent
                        radius: width / 2
                        color: "transparent"
                        border.width: 2
                        border.color: "#F2F2F7"
                        // Arc-ish look via clipped opacity ring.
                        opacity: 0.9

                        Rectangle {
                            width: 5
                            height: 5
                            radius: 2.5
                            color: "#F2F2F7"
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.top: parent.top
                            anchors.topMargin: 1
                        }

                        RotationAnimation on rotation {
                            from: 0
                            to: 360
                            duration: 700
                            loops: Animation.Infinite
                            running: loadingBubble.visible
                        }
                    }
                }

                Text {
                    text: qsTr("Working…")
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
            x: overlay.panelLocalX
            y: overlay.panelLocalY
            width: overlay.panelLocalW
            height: overlay.panelLocalH
            radius: 18
            blurAmount: 1.0
            blurMax: 80
            shadowBlur: 36
            shadowY: 12

            scale: visible ? 1 : 0.96
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
            Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

            function clampPanel(syncMask) {
                const minH = backend.chatOpen ? 200 : overlay.compactPanelH
                overlay.panelLocalW = Math.min(Math.max(300, overlay.panelLocalW), overlay.width - 16)
                overlay.panelLocalH = Math.min(Math.max(minH, overlay.panelLocalH), overlay.height - 16)
                overlay.panelLocalX = Math.min(Math.max(8, overlay.panelLocalX), overlay.width - overlay.panelLocalW - 8)
                overlay.panelLocalY = Math.min(Math.max(8, overlay.panelLocalY), overlay.height - overlay.panelLocalH - 8)
                if (syncMask !== false)
                    overlay.syncInputRegion()
            }

            ColumnLayout {
                id: panelCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                // Draggable header — drag MouseArea lives inside so it doesn't eat ColumnLayout space
                Item {
                    id: headerWrap
                    Layout.fillWidth: true
                    Layout.preferredHeight: backend.chatOpen ? 42 : 54

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.SizeAllCursor
                        property real startPanelX
                        property real startPanelY
                        property real startMouseX
                        property real startMouseY
                        onPressed: (mouse) => {
                            overlay.panelInteracting = true
                            overlay.syncInputRegion()
                            const p = mapToItem(overlay.contentItem, mouse.x, mouse.y)
                            startMouseX = p.x
                            startMouseY = p.y
                            startPanelX = overlay.panelLocalX
                            startPanelY = overlay.panelLocalY
                        }
                        onPositionChanged: (mouse) => {
                            if (!pressed)
                                return
                            const p = mapToItem(overlay.contentItem, mouse.x, mouse.y)
                            overlay.panelLocalX = startPanelX + (p.x - startMouseX)
                            overlay.panelLocalY = startPanelY + (p.y - startMouseY)
                            panel.clampPanel(false)
                        }
                        onReleased: {
                            overlay.panelInteracting = false
                            panel.clampPanel(true)
                        }
                        onCanceled: {
                            overlay.panelInteracting = false
                            panel.clampPanel(true)
                        }
                    }

                    RowLayout {
                        id: headerRow
                        anchors.fill: parent
                        spacing: 10
                        z: 2

                        Item {
                            Layout.preferredWidth: backend.chatOpen ? 56 : 72
                            Layout.preferredHeight: parent.height

                            Image {
                                anchors.fill: parent
                                source: backend.previewUrl
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: false
                                cache: false
                                smooth: true
                            }

                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    overlay.previewExpanded = true
                                    overlay.syncInputRegion()
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label {
                                text: backend.chatOpen ? qsTr("Chat") : qsTr("Ask about this")
                                color: "#F2F2F7"
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }
                            Label {
                                text: backend.model.length ? backend.model : backend.provider
                                color: "#CCE8E8ED"
                                font.pixelSize: 11
                                elide: Text.ElideRight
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
                }

                Label {
                    visible: backend.error.length > 0
                    text: backend.error
                    color: "#FFB4A8"
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    font.pixelSize: 11
                    z: 2
                }

                // Chat transcript
                ScrollView {
                    id: chatScroll
                    visible: backend.chatOpen
                    Layout.fillWidth: true
                    Layout.fillHeight: backend.chatOpen
                    Layout.preferredHeight: backend.chatOpen ? -1 : 0
                    Layout.maximumHeight: backend.chatOpen ? -1 : 0
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    Column {
                        id: chatColumn
                        width: chatScroll.availableWidth
                        spacing: 8

                        Repeater {
                            model: backend.chatMessages
                            delegate: Rectangle {
                                required property var modelData
                                width: chatColumn.width
                                height: bubbleText.implicitHeight + 16
                                radius: 12
                                color: modelData.role === "user" ? "#28FFFFFF" : "#14FFFFFF"

                                Text {
                                    id: bubbleText
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 8
                                    text: modelData.text
                                    color: "#F2F2F7"
                                    wrapMode: Text.Wrap
                                    textFormat: modelData.role === "assistant" ? Text.MarkdownText : Text.PlainText
                                    font.pixelSize: 12
                                }
                            }
                        }

                        Rectangle {
                            visible: backend.streaming || backend.answer.length > 0
                            width: chatColumn.width
                            height: liveText.implicitHeight + 16
                            radius: 12
                            color: "#14FFFFFF"

                            Text {
                                id: liveText
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 8
                                text: backend.answer.length ? backend.answer : qsTr("…")
                                color: "#F2F2F7"
                                wrapMode: Text.Wrap
                                textFormat: Text.MarkdownText
                                font.pixelSize: 12
                            }
                        }
                    }

                    Connections {
                        target: backend
                        function onAnswerChanged() { Qt.callLater(() => chatScroll.ScrollBar.vertical.position = 1.0) }
                        function onChatChanged() { Qt.callLater(() => chatScroll.ScrollBar.vertical.position = 1.0) }
                    }
                }

                // Composer — always above chat chrome
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36
                    spacing: 8
                    z: 3

                    TextField {
                        id: askField
                        Layout.fillWidth: true
                        Layout.preferredHeight: 36
                        // Material's style animates its placeholder up and out of the
                        // box when the field gets focus or text ("FloatingPlaceholder"),
                        // which lands it on top of our rounded background. Use an empty
                        // placeholder and paint a static hint inside the field instead.
                        placeholderText: ""
                        enabled: !backend.streaming
                        color: "#F2F2F7"
                        font.pixelSize: 13
                        verticalAlignment: TextInput.AlignVCenter
                        leftPadding: 12
                        rightPadding: 12
                        onAccepted: {
                            backend.submitAsk(text)
                            text = ""
                        }
                        Keys.onEscapePressed: (event) => {
                            overlay.handleEscape()
                            event.accepted = true
                        }
                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: askField.leftPadding
                            anchors.right: parent.right
                            anchors.rightMargin: askField.rightPadding
                            anchors.verticalCenter: parent.verticalCenter
                            text: backend.chatOpen ? qsTr("Follow up…") : qsTr("Ask…")
                            color: "#99E8E8ED"
                            opacity: askField.enabled ? 1 : 0.4
                            elide: Text.ElideRight
                            font.pixelSize: 13
                            visible: !askField.text.length && !askField.preeditText
                        }
                        background: Rectangle {
                            radius: 10
                            color: "#33FFFFFF"
                            border.color: askField.activeFocus ? "#66FFFFFF" : "#22FFFFFF"
                            border.width: 1
                        }
                    }

                    QuietButton {
                        primary: true
                        text: backend.streaming ? qsTr("Stop") : qsTr("Ask")
                        onClicked: {
                            if (backend.streaming) {
                                backend.cancelStream()
                            } else {
                                backend.submitAsk(askField.text)
                                askField.text = ""
                            }
                        }
                    }

                    IconButton {
                        visible: backend.chatOpen
                        kind: "copy"
                        onClicked: backend.copyAnswer()
                    }
                }
            }

            // Resize handle — track in overlay coords so moving the corner doesn't jitter
            MouseArea {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                width: 18
                height: 18
                cursorShape: Qt.SizeFDiagCursor
                z: 5
                property real startW
                property real startH
                property real startMouseX
                property real startMouseY
                onPressed: (mouse) => {
                    overlay.panelInteracting = true
                    overlay.syncInputRegion()
                    const p = mapToItem(overlay.contentItem, mouse.x, mouse.y)
                    startMouseX = p.x
                    startMouseY = p.y
                    startW = overlay.panelLocalW
                    startH = overlay.panelLocalH
                }
                onPositionChanged: (mouse) => {
                    if (!pressed)
                        return
                    const p = mapToItem(overlay.contentItem, mouse.x, mouse.y)
                    overlay.panelLocalW = startW + (p.x - startMouseX)
                    overlay.panelLocalH = startH + (p.y - startMouseY)
                    panel.clampPanel(false)
                }
                onReleased: {
                    overlay.panelInteracting = false
                    panel.clampPanel(true)
                }
                onCanceled: {
                    overlay.panelInteracting = false
                    panel.clampPanel(true)
                }

                Canvas {
                    anchors.fill: parent
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.strokeStyle = "rgba(242,242,247,0.55)"
                        ctx.lineWidth = 1.5
                        ctx.beginPath()
                        ctx.moveTo(4, height - 4)
                        ctx.lineTo(width - 4, height - 4)
                        ctx.lineTo(width - 4, 4)
                        ctx.stroke()
                    }
                    Component.onCompleted: requestPaint()
                }
            }
        }

        // Expanded selection preview — click thumb to open, Esc / backdrop to close.
        Item {
            id: previewLightbox
            anchors.fill: parent
            z: 6
            visible: overlay.previewExpanded && backend.hasPreview
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }

            Rectangle {
                anchors.fill: parent
                color: "#CC0A0A0C"
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        overlay.previewExpanded = false
                        overlay.syncInputRegion()
                    }
                }
            }

            GlassChrome {
                id: previewCard
                backdrop: captureBuffer
                anchors.centerIn: parent
                width: Math.min(overlay.width - 48, Math.max(320, expandedImage.implicitWidth + 28))
                height: Math.min(overlay.height - 48, Math.max(220, expandedImage.implicitHeight + 64))
                radius: 20
                blurAmount: 1.0
                scale: previewLightbox.visible ? 1 : 0.96
                Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

                MouseArea {
                    anchors.fill: parent
                    onClicked: { /* swallow — don't close when clicking the image card */ }
                }

                Column {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Row {
                        width: parent.width
                        spacing: 8
                        Text {
                            text: qsTr("Selection")
                            color: "#F2F2F7"
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            style: Text.Outline
                            styleColor: "#66000000"
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 44
                        }
                        IconButton {
                            kind: "close"
                            onClicked: {
                                overlay.previewExpanded = false
                                overlay.syncInputRegion()
                            }
                        }
                    }

                    Image {
                        id: expandedImage
                        width: parent.width
                        height: parent.height - 44
                        source: backend.previewUrl
                        fillMode: Image.PreserveAspectFit
                        asynchronous: false
                        cache: false
                        smooth: true
                        mipmap: true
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
