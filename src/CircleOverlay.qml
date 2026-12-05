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
    property real panelLocalW: 372
    property real panelLocalH: 184
    property bool panelInteracting: false
    readonly property real compactPanelH: backend.hasHighlightedText ? 270 : 184
    readonly property real chatPanelH: 360
    readonly property bool selectingMode: backend.overlayVisible && !backend.hasPreview
    readonly property bool highlightMode: backend.selectionMode === 1
    readonly property bool hasTextSelection: backend.hasHighlightedText

    onWidthChanged: backend.setOverlaySize(width, height)
    onHeightChanged: backend.setOverlaySize(width, height)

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
        if (backend.helpVisible) {
            backend.helpVisible = false
            return
        }
        backend.dismiss()
    }

    function syncInputRegion() {
        if (!backend.overlayVisible) {
            backend.setOverlayInputRegion(overlay, false)
            return
        }
        // Keep the full frozen overlay interactive so resize handles, candidate chips,
        // the top mode pill, and click-outside redraw always work reliably on Wayland.
        backend.configureOverlayWindow(overlay, !backend.settingsVisible, backend.overlayScreen)
        backend.setOverlayInputRegion(overlay, false)
    }

    function syncPanelFromBackend() {
        const minW = backend.chatOpen ? 410 : 372
        const minH = backend.chatOpen ? chatPanelH : compactPanelH
        panelLocalW = Math.max(minW, panelLocalW)
        panelLocalH = Math.max(minH, panelLocalH)
        if (!backend.chatOpen) {
            panelLocalW = 372
            panelLocalH = compactPanelH
        }
        panelLocalX = backend.panelX
        panelLocalY = backend.panelY
        panelLocalX = Math.min(Math.max(12, panelLocalX), overlay.width - panelLocalW - 12)
        panelLocalY = Math.min(Math.max(68, panelLocalY), overlay.height - panelLocalH - 12)
        syncInputRegion()
    }

    Connections {
        target: backend
        function onOverlayChanged() {
            if (backend.overlayVisible) {
                backend.setOverlaySize(overlay.width, overlay.height)
                backend.configureOverlayWindow(overlay, !backend.settingsVisible, backend.overlayScreen)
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
                backend.configureOverlayWindow(overlay, !backend.settingsVisible, backend.overlayScreen)
                if (!backend.settingsVisible)
                    Qt.callLater(overlay.grabKeys)
                Qt.callLater(overlay.syncInputRegion)
            }
        }
        function onSelectionChanged() {
            if (!backend.hasPreview) {
                previewExpanded = false
                panelLocalW = 372
                panelLocalH = compactPanelH
            } else {
                syncPanelFromBackend()
                askField.forceActiveFocus()
            }
            Qt.callLater(overlay.syncInputRegion)
            if (!backend.hasPreview && backend.overlayVisible)
                Qt.callLater(overlay.grabKeys)
        }
        function onHighlightedTextChanged() {
            if (backend.hasPreview && !backend.chatOpen) {
                panelLocalH = Math.max(panelLocalH, compactPanelH)
                panelLocalY = Math.min(Math.max(68, panelLocalY), overlay.height - panelLocalH - 12)
            }
        }
        function onChatChanged() {
            if (!backend.hasPreview)
                return
            if (backend.chatOpen) {
                panelLocalW = Math.max(panelLocalW, 410)
                panelLocalH = Math.max(panelLocalH, chatPanelH)
                panelLocalX = Math.min(panelLocalX, overlay.width - panelLocalW - 12)
                panelLocalY = Math.min(panelLocalY, overlay.height - panelLocalH - 12)
            }
            Qt.callLater(overlay.syncInputRegion)
        }
        function onCapturingChanged() {
            if (backend.overlayVisible && !backend.capturing && !backend.hasPreview)
                Qt.callLater(overlay.grabKeys)
        }
    }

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
        property string kind: "close"
        property bool primary: false
        property string tooltipText: ""
        signal clicked()

        width: 34
        height: 34
        opacity: enabled ? 1 : 0.4

        readonly property url iconSource: {
            if (kind === "close") return "qrc:/icons/close.svg"
            if (kind === "recircle") return "qrc:/icons/recircle.svg"
            if (kind === "settings") return "qrc:/icons/settings.svg"
            if (kind === "copy") return "qrc:/icons/copy.svg"
            if (kind === "lasso") return "qrc:/icons/lasso.svg"
            if (kind === "highlighter") return "qrc:/icons/highlighter.svg"
            if (kind === "expand") return "qrc:/icons/expand.svg"
            if (kind === "check") return "qrc:/icons/check.svg"
            return ""
        }

        Rectangle {
            anchors.fill: parent
            radius: 10
            color: {
                if (ibtn.primary)
                    return area.pressed ? "#55FFFFFF" : (area.containsMouse ? "#44FFFFFF" : "#33FFFFFF")
                return area.pressed ? "#33FFFFFF" : (area.containsMouse ? "#28FFFFFF" : "#18FFFFFF")
            }
        }

        Image {
            anchors.centerIn: parent
            width: 18
            height: 18
            source: ibtn.iconSource
            sourceSize.width: 36
            sourceSize.height: 36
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
        leftPadding: primary ? 13 : 10
        rightPadding: primary ? 13 : 10
        topPadding: 0
        bottomPadding: 0
        implicitHeight: 30
        implicitWidth: Math.max(primary ? 54 : 46, contentItem.implicitWidth + leftPadding + rightPadding)
        contentItem: Text {
            text: qbtn.text
            color: "#F2F2F7"
            font.pixelSize: 12
            font.weight: qbtn.primary ? Font.DemiBold : Font.Medium
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 9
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
            // Don't hijack typing when the user is editing a prompt or selecting text in the snippet box.
            const typingInField = askField.activeFocus || textSnippetArea.activeFocus
            if (event.key === Qt.Key_Tab) {
                backend.selectionMode = backend.selectionMode === 0 ? 1 : 0
                event.accepted = true
                return
            }
            if (typingInField)
                return
            if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_C) {
                if (backend.hasHighlightedText)
                    backend.copyHighlightedText()
                else if (backend.chatOpen)
                    backend.copyAnswer()
                event.accepted = true
                return
            }
            if (event.key === Qt.Key_Question)
                backend.helpVisible = !backend.helpVisible
            else if (event.key === Qt.Key_1 || event.key === Qt.Key_C)
                backend.selectionMode = 0
            else if (event.key === Qt.Key_2 || event.key === Qt.Key_T || event.key === Qt.Key_H)
                backend.selectionMode = 1
            else if (event.key === Qt.Key_BracketRight)
                backend.cycleCandidate(1)
            else if (event.key === Qt.Key_BracketLeft)
                backend.cycleCandidate(-1)
        }

        // Frozen screenshot underneath everything.
        Image {
            id: freezeImage
            anchors.fill: parent
            source: backend.freezeUrl
            fillMode: Image.PreserveAspectCrop
            asynchronous: false
            cache: false
            smooth: true
            visible: backend.overlayVisible && backend.freezeUrl.length > 0
        }

        // Background drawing & click-outside-to-reselect surface.
        // Sits below selectionFrame handles (z: 2), panels (z: 4), and modePill (z: 5).
        MouseArea {
            id: drawArea
            anchors.fill: parent
            z: 1
            enabled: backend.overlayVisible && !backend.capturing && !backend.settingsVisible && !overlay.previewExpanded
            acceptedButtons: Qt.LeftButton
            hoverEnabled: true
            cursorShape: overlay.highlightMode ? Qt.IBeamCursor : Qt.CrossCursor
            focus: false
            onPressed: (mouse) => {
                if (backend.streaming || backend.capturing)
                    return
                if (mouse.button !== Qt.LeftButton)
                    return
                // Hold Shift in Circle mode to temporarily highlight text.
                if ((mouse.modifiers & Qt.ShiftModifier) && backend.selectionMode === 0)
                    backend.selectionMode = 1
                keyScope.forceActiveFocus()
                backend.beginStroke(mouse.x, mouse.y)
            }
            onPositionChanged: (mouse) => {
                overlay.tipX = mouse.x
                overlay.tipY = mouse.y
                if (pressed && backend.drawing) {
                    backend.addStrokePoint(mouse.x, mouse.y)
                    if (overlay.highlightMode)
                        backend.updateLiveHighlight()
                }
            }
            onReleased: {
                if (!backend.drawing)
                    return
                backend.endStroke(overlay.width, overlay.height)
            }
            onDoubleClicked: (mouse) => {
                if (overlay.highlightMode && !backend.streaming && !backend.capturing) {
                    backend.beginStroke(mouse.x - 4, mouse.y)
                    backend.addStrokePoint(mouse.x + 4, mouse.y)
                    backend.endStroke(overlay.width, overlay.height)
                }
            }
        }

        // Faint OCR word outlines in Highlight mode so users see selectable text on screen.
        Repeater {
            model: overlay.highlightMode ? backend.detectedWordBoxes : []
            delegate: Rectangle {
                required property var modelData
                x: modelData.x
                y: modelData.y
                width: modelData.width
                height: modelData.height
                color: "#12FFD60A"
                border.width: 1
                border.color: "#2EFFFFFF"
                radius: 3
                z: 1
            }
        }

        // Active luminous word highlights (live while dragging and persistent after release).
        Repeater {
            model: backend.highlightedWordBoxes
            delegate: Rectangle {
                required property var modelData
                x: modelData.x
                y: modelData.y
                width: modelData.width
                height: modelData.height
                color: "#52FFD60A"
                border.width: 1
                border.color: "#CCFFD60A"
                radius: 3
                visible: backend.selectionMode === 1 || backend.hasHighlightedText
                z: 2
            }
        }

        // True 4-band dim scrim + crisp accent border + 8 resize handles + candidate stepper.
        Item {
            id: selectionFrame
            anchors.fill: parent
            visible: backend.hasPreview && backend.selectionRect.valid && !backend.drawing
            z: 2

            property rect sel: Qt.rect(backend.selectionRect.x, backend.selectionRect.y,
                                       backend.selectionRect.width, backend.selectionRect.height)

            // Four surrounding dim bands so the selected area itself stays 100% clear.
            Rectangle {
                x: 0; y: 0
                width: parent.width
                height: Math.max(0, selectionFrame.sel.y)
                color: "#5C000000"
            }
            Rectangle {
                x: 0; y: selectionFrame.sel.y + selectionFrame.sel.height
                width: parent.width
                height: Math.max(0, parent.height - (selectionFrame.sel.y + selectionFrame.sel.height))
                color: "#5C000000"
            }
            Rectangle {
                x: 0; y: selectionFrame.sel.y
                width: Math.max(0, selectionFrame.sel.x)
                height: selectionFrame.sel.height
                color: "#5C000000"
            }
            Rectangle {
                x: selectionFrame.sel.x + selectionFrame.sel.width
                y: selectionFrame.sel.y
                width: Math.max(0, parent.width - (selectionFrame.sel.x + selectionFrame.sel.width))
                height: selectionFrame.sel.height
                color: "#5C000000"
            }

            // Selection border + subtle outer glow
            Rectangle {
                x: selectionFrame.sel.x
                y: selectionFrame.sel.y
                width: selectionFrame.sel.width
                height: selectionFrame.sel.height
                color: "transparent"
                border.width: 2
                border.color: theme.accent
                radius: 6

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -2
                    radius: parent.radius + 2
                    color: "transparent"
                    border.width: 3
                    border.color: theme.accent
                    opacity: 0.30
                }
            }

            // Detection kind badge (top-left of selection, clamped on-screen)
            GlassChrome {
                x: Math.min(Math.max(12, selectionFrame.sel.x), overlay.width - width - 12)
                y: selectionFrame.sel.y > 40 ? selectionFrame.sel.y - height - 8 : selectionFrame.sel.y + 8
                width: badgeRow.width + 18
                height: 26
                radius: 13
                backdrop: null

                Row {
                    id: badgeRow
                    anchors.centerIn: parent
                    spacing: 6

                    Rectangle {
                        width: 6
                        height: 6
                        radius: 3
                        color: theme.accent
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        text: backend.selectionKind.length ? backend.selectionKind : qsTr("Region")
                        color: "#F2F2F7"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        text: selectionFrame.sel.width.toFixed(0) + "×" + selectionFrame.sel.height.toFixed(0)
                        color: "#CCE8E8ED"
                        font.pixelSize: 10
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
            }

            // Candidate Tighter / Expand stepper when multiple nested candidates were detected
            GlassChrome {
                visible: backend.candidateCount > 1 && !overlay.hasTextSelection
                x: Math.min(Math.max(12, selectionFrame.sel.x + selectionFrame.sel.width - width), overlay.width - width - 12)
                y: selectionFrame.sel.y > 40 ? selectionFrame.sel.y - height - 8 : selectionFrame.sel.y + 8
                width: candRow.width + 16
                height: 28
                radius: 14
                backdrop: null

                Row {
                    id: candRow
                    anchors.centerIn: parent
                    spacing: 4

                    Rectangle {
                        width: 24; height: 22; radius: 7
                        color: prevCandArea.containsMouse ? "#38FFFFFF" : "#1EFFFFFF"
                        opacity: backend.candidateIndex > 0 ? 1.0 : 0.35
                        Text {
                            anchors.centerIn: parent
                            text: "−"
                            color: "#F2F2F7"
                            font.pixelSize: 13
                            font.weight: Font.Bold
                        }
                        MouseArea {
                            id: prevCandArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            enabled: backend.candidateIndex > 0
                            onClicked: backend.cycleCandidate(-1)
                        }
                    }

                    Text {
                        text: (backend.candidateIndex + 1) + "/" + backend.candidateCount
                        color: "#E8E8ED"
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    Rectangle {
                        width: 24; height: 22; radius: 7
                        color: nextCandArea.containsMouse ? "#38FFFFFF" : "#1EFFFFFF"
                        opacity: backend.candidateIndex < backend.candidateCount - 1 ? 1.0 : 0.35
                        Text {
                            anchors.centerIn: parent
                            text: "+"
                            color: "#F2F2F7"
                            font.pixelSize: 13
                            font.weight: Font.Bold
                        }
                        MouseArea {
                            id: nextCandArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            enabled: backend.candidateIndex < backend.candidateCount - 1
                            onClicked: backend.cycleCandidate(1)
                        }
                    }
                }
            }

            // 8 explicit resize handles (4 corners + 4 edges)
            Repeater {
                model: [
                    {x: 0,   y: 0,   left: true,  right: false, top: true,  bottom: false, cur: Qt.SizeFDiagCursor},
                    {x: 0.5, y: 0,   left: false, right: false, top: true,  bottom: false, cur: Qt.SizeVerCursor},
                    {x: 1,   y: 0,   left: false, right: true,  top: true,  bottom: false, cur: Qt.SizeBDiagCursor},
                    {x: 0,   y: 0.5, left: true,  right: false, top: false, bottom: false, cur: Qt.SizeHorCursor},
                    {x: 1,   y: 0.5, left: false, right: true,  top: false, bottom: false, cur: Qt.SizeHorCursor},
                    {x: 0,   y: 1,   left: true,  right: false, top: false, bottom: true,  cur: Qt.SizeBDiagCursor},
                    {x: 0.5, y: 1,   left: false, right: false, top: false, bottom: true,  cur: Qt.SizeVerCursor},
                    {x: 1,   y: 1,   left: false, right: true,  top: false, bottom: true,  cur: Qt.SizeFDiagCursor}
                ]
                delegate: Rectangle {
                    required property var modelData
                    x: selectionFrame.sel.x + modelData.x * selectionFrame.sel.width - 5
                    y: selectionFrame.sel.y + modelData.y * selectionFrame.sel.height - 5
                    width: 10
                    height: 10
                    radius: 5
                    color: "#FFFFFF"
                    border.width: 2
                    border.color: theme.accent
                    visible: backend.hasPreview && !backend.drawing

                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -8
                        cursorShape: modelData.cur
                        property real startL
                        property real startT
                        property real startR
                        property real startB
                        property real startMX
                        property real startMY
                        onPressed: (mouse) => {
                            const p = mapToItem(overlay.contentItem, mouse.x, mouse.y)
                            startMX = p.x
                            startMY = p.y
                            startL = selectionFrame.sel.x
                            startT = selectionFrame.sel.y
                            startR = selectionFrame.sel.x + selectionFrame.sel.width
                            startB = selectionFrame.sel.y + selectionFrame.sel.height
                        }
                        onPositionChanged: (mouse) => {
                            if (!pressed) return
                            const p = mapToItem(overlay.contentItem, mouse.x, mouse.y)
                            const dx = p.x - startMX
                            const dy = p.y - startMY
                            const minSz = 20
                            let l = startL, t = startT, r = startR, b = startB
                            if (modelData.left)
                                l = Math.min(r - minSz, Math.max(0, startL + dx))
                            if (modelData.right)
                                r = Math.max(l + minSz, Math.min(overlay.width, startR + dx))
                            if (modelData.top)
                                t = Math.min(b - minSz, Math.max(0, startT + dy))
                            if (modelData.bottom)
                                b = Math.max(t + minSz, Math.min(overlay.height, startB + dy))
                            backend.adjustSelection(l, t, r - l, b - t)
                        }
                    }
                }
            }
        }

        // Circle/lasso stroke canvas (visible while actively drawing in Circle mode).
        Canvas {
            id: strokeCanvas
            anchors.fill: parent
            z: 3
            visible: backend.drawing && !backend.capturing && backend.selectionMode === 0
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

                ctx.lineJoin = "round"
                ctx.lineCap = "round"

                function strokePath(w, color) {
                    ctx.strokeStyle = color
                    ctx.lineWidth = w
                    ctx.beginPath()
                    ctx.moveTo(pts[0].x, pts[0].y)
                    for (let i = 1; i < pts.length; ++i)
                        ctx.lineTo(pts[i].x, pts[i].y)
                    ctx.stroke()
                }

                strokePath(8, "rgba(0, 0, 0, 0.28)")
                strokePath(3, theme.accent)
            }

            Connections {
                target: backend
                function onStrokeChanged() { strokeCanvas.requestPaint() }
            }
        }

        // Highlighter ribbon canvas (visible while actively brushing in Highlight mode).
        Canvas {
            id: highlightCanvas
            anchors.fill: parent
            z: 3
            visible: backend.drawing && !backend.capturing && backend.selectionMode === 1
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

                ctx.lineJoin = "round"
                ctx.lineCap = "round"
                ctx.strokeStyle = "rgba(255, 214, 10, 0.34)"
                ctx.lineWidth = 26
                ctx.beginPath()
                ctx.moveTo(pts[0].x, pts[0].y)
                for (let i = 1; i < pts.length; ++i)
                    ctx.lineTo(pts[i].x, pts[i].y)
                ctx.stroke()
            }

            Connections {
                target: backend
                function onStrokeChanged() { highlightCanvas.requestPaint() }
            }
        }

        // Subtle cursor-following helper tip before selection starts.
        GlassChrome {
            id: tipBubble
            z: 3
            backdrop: null
            visible: overlay.selectingMode && !backend.settingsVisible && !backend.capturing && !backend.drawing
            width: tipRow.width + 20
            height: 30
            radius: 15
            shadowBlur: 16
            shadowY: 4
            x: Math.min(Math.max(12, overlay.tipX + 18), overlay.width - width - 12)
            y: Math.min(Math.max(66, overlay.tipY + 18), overlay.height - height - 12)

            Behavior on x { NumberAnimation { duration: 55; easing.type: Easing.OutCubic } }
            Behavior on y { NumberAnimation { duration: 55; easing.type: Easing.OutCubic } }

            Row {
                id: tipRow
                anchors.centerIn: parent
                spacing: 7

                Rectangle {
                    width: 6
                    height: 6
                    radius: 3
                    color: overlay.highlightMode ? "#FFD60A" : theme.accent
                    anchors.verticalCenter: parent.verticalCenter
                }

                Text {
                    text: backend.error.length
                          ? backend.error
                          : (overlay.highlightMode
                             ? qsTr("Brush over text to highlight")
                             : qsTr("Click an object, or circle a region"))
                    color: "#F2F2F7"
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }

        // Top-center floating mode pill
        GlassChrome {
            id: modePill
            z: 5
            backdrop: null
            visible: backend.overlayVisible && !backend.settingsVisible && !overlay.previewExpanded
            x: (overlay.width - width) / 2
            y: 16
            width: pillRow.width + 18
            height: 42
            radius: 21
            shadowBlur: 22
            shadowY: 6

            Row {
                id: pillRow
                anchors.centerIn: parent
                spacing: 6

                // Circle mode pill tab
                Rectangle {
                    height: 32
                    width: circleTabRow.width + 18
                    radius: 16
                    color: backend.selectionMode === 0
                           ? "#38FFFFFF"
                           : (circleTabArea.containsMouse ? "#20FFFFFF" : "transparent")

                    Row {
                        id: circleTabRow
                        anchors.centerIn: parent
                        spacing: 6
                        Image {
                            width: 16; height: 16
                            source: "qrc:/icons/lasso.svg"
                            sourceSize.width: 32; sourceSize.height: 32
                            smooth: true
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: qsTr("Circle")
                            color: backend.selectionMode === 0 ? "#FFFFFF" : "#B8E8E8ED"
                            font.pixelSize: 12
                            font.weight: backend.selectionMode === 0 ? Font.DemiBold : Font.Medium
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    MouseArea {
                        id: circleTabArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.selectionMode = 0
                    }
                }

                // Highlight text mode pill tab
                Rectangle {
                    height: 32
                    width: highlightTabRow.width + 18
                    radius: 16
                    color: backend.selectionMode === 1
                           ? "#38FFFFFF"
                           : (highlightTabArea.containsMouse ? "#20FFFFFF" : "transparent")

                    Row {
                        id: highlightTabRow
                        anchors.centerIn: parent
                        spacing: 6
                        Image {
                            width: 16; height: 16
                            source: "qrc:/icons/highlighter.svg"
                            sourceSize.width: 32; sourceSize.height: 32
                            smooth: true
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: backend.ocrDetecting ? qsTr("Detecting text…") : qsTr("Highlight")
                            color: backend.selectionMode === 1 ? "#FFD60A" : "#B8E8E8ED"
                            font.pixelSize: 12
                            font.weight: backend.selectionMode === 1 ? Font.DemiBold : Font.Medium
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    MouseArea {
                        id: highlightTabArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.selectionMode = 1
                    }
                }

                Rectangle {
                    width: 1
                    height: 18
                    color: "#33FFFFFF"
                    anchors.verticalCenter: parent.verticalCenter
                }

                IconButton {
                    width: 30; height: 30
                    kind: "settings"
                    onClicked: backend.settingsVisible = true
                }
                IconButton {
                    width: 30; height: 30
                    kind: "close"
                    onClicked: backend.dismiss()
                }
            }
        }

        // Mouse-following loader while object detection or ROI OCR runs.
        GlassChrome {
            id: loadingBubble
            z: 5
            backdrop: null
            visible: backend.overlayVisible && (backend.capturing || (backend.ocrDetecting && backend.hasPreview)) && !backend.settingsVisible
            width: loadingRow.width + 22
            height: 32
            radius: 16
            shadowBlur: 18
            shadowY: 5
            x: Math.min(Math.max(12, overlay.tipX + 18), overlay.width - width - 12)
            y: Math.min(Math.max(66, overlay.tipY + 18), overlay.height - height - 12)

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
                        anchors.fill: parent
                        radius: width / 2
                        color: "transparent"
                        border.width: 2
                        border.color: "#F2F2F7"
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
                    text: backend.ocrDetecting ? qsTr("Reading text…") : qsTr("Detecting…")
                    color: "#F2F2F7"
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }

        // Unified floating Ask & Text Highlight panel (handles image asks, text highlights, and chat seamlessly)
        GlassChrome {
            id: panel
            z: 4
            backdrop: freezeImage
            visible: backend.hasPreview && !backend.drawing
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
                const minH = backend.chatOpen ? 240 : overlay.compactPanelH
                overlay.panelLocalW = Math.min(Math.max(320, overlay.panelLocalW), overlay.width - 24)
                overlay.panelLocalH = Math.min(Math.max(minH, overlay.panelLocalH), overlay.height - 80)
                overlay.panelLocalX = Math.min(Math.max(12, overlay.panelLocalX), overlay.width - overlay.panelLocalW - 12)
                overlay.panelLocalY = Math.min(Math.max(68, overlay.panelLocalY), overlay.height - overlay.panelLocalH - 12)
                if (syncMask !== false)
                    overlay.syncInputRegion()
            }

            ColumnLayout {
                id: panelCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                // Draggable header
                Item {
                    id: headerWrap
                    Layout.fillWidth: true
                    Layout.preferredHeight: backend.chatOpen ? 42 : 52

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.SizeAllCursor
                        property real startPanelX
                        property real startPanelY
                        property real startMouseX
                        property real startMouseY
                        onPressed: (mouse) => {
                            overlay.panelInteracting = true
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
                            Layout.preferredWidth: backend.chatOpen ? 52 : 68
                            Layout.preferredHeight: parent.height

                            Rectangle {
                                anchors.fill: parent
                                radius: 8
                                color: "#22000000"
                                clip: true

                                Image {
                                    anchors.fill: parent
                                    source: backend.previewUrl
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: false
                                    cache: false
                                    smooth: true
                                }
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
                            spacing: 2
                            Row {
                                spacing: 6
                                Label {
                                    text: backend.chatOpen
                                          ? qsTr("Chat")
                                          : (overlay.hasTextSelection ? qsTr("Highlighted text") : qsTr("Ask about this"))
                                    color: "#F2F2F7"
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                                Rectangle {
                                    visible: backend.selectionKind.length > 0 && !backend.chatOpen
                                    radius: 6
                                    color: "#26FFFFFF"
                                    height: 18
                                    width: kindLabel.implicitWidth + 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    Text {
                                        id: kindLabel
                                        anchors.centerIn: parent
                                        text: backend.selectionKind
                                        color: "#E8E8ED"
                                        font.pixelSize: 10
                                        font.weight: Font.Medium
                                    }
                                }
                            }
                            Label {
                                text: backend.model.length ? backend.model : backend.provider
                                color: "#B8E8E8ED"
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

                // Extracted / highlighted text box (collapsible once chat starts)
                ScrollView {
                    visible: overlay.hasTextSelection && !backend.chatOpen
                    Layout.fillWidth: true
                    Layout.preferredHeight: visible ? Math.min(104, Math.max(44, textSnippetArea.contentHeight + 16)) : 0
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    z: 2

                    TextArea {
                        id: textSnippetArea
                        text: backend.highlightedText
                        readOnly: true
                        selectByMouse: true
                        wrapMode: Text.Wrap
                        color: "#F2F2F7"
                        font.pixelSize: 12
                        padding: 8
                        background: Rectangle {
                            radius: 10
                            color: "#22FFFFFF"
                            border.color: "#22FFD60A"
                            border.width: 1
                        }
                    }
                }

                // Quick actions for highlighted text (Copy + Explain/Translate/Summarize)
                Flow {
                    visible: overlay.hasTextSelection && !backend.chatOpen
                    Layout.fillWidth: true
                    spacing: 6
                    z: 2

                    QuietButton {
                        id: copyTextBtn
                        primary: true
                        property bool justCopied: false
                        text: justCopied ? qsTr("Copied!") : qsTr("Copy Text")
                        onClicked: {
                            backend.copyHighlightedText()
                            justCopied = true
                            copyResetTimer.restart()
                        }
                        Timer {
                            id: copyResetTimer
                            interval: 1200
                            onTriggered: copyTextBtn.justCopied = false
                        }
                    }

                    Repeater {
                        model: [qsTr("Explain"), qsTr("Translate"), qsTr("Summarize")]
                        delegate: QuietButton {
                            required property string modelData
                            text: modelData
                            onClicked: backend.askHighlighted(modelData)
                        }
                    }
                }

                // Quick actions for visual/object selection before chat starts
                Flow {
                    visible: !overlay.hasTextSelection && !backend.chatOpen
                    Layout.fillWidth: true
                    spacing: 6
                    z: 2

                    Repeater {
                        model: [qsTr("What is this?"), qsTr("Extract text"), qsTr("Explain")]
                        delegate: QuietButton {
                            required property string modelData
                            text: modelData
                            onClicked: {
                                if (modelData === qsTr("Extract text")) {
                                    backend.extractTextFromSelection()
                                } else {
                                    backend.submitAsk(modelData)
                                }
                            }
                        }
                    }
                }

                // Chat transcript (works for both image asks and highlighted-text asks!)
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

                // Unified composer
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
                            if (overlay.hasTextSelection && !backend.chatOpen)
                                backend.askHighlighted(text)
                            else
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
                            text: backend.chatOpen
                                  ? qsTr("Follow up…")
                                  : (overlay.hasTextSelection ? qsTr("Ask about this text…") : qsTr("Ask…"))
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
                        implicitHeight: 36
                        text: backend.streaming ? qsTr("Stop") : qsTr("Ask")
                        onClicked: {
                            if (backend.streaming) {
                                backend.cancelStream()
                            } else {
                                if (overlay.hasTextSelection && !backend.chatOpen)
                                    backend.askHighlighted(askField.text)
                                else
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

            // Bottom-right panel resize handle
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

        // Expanded selection preview lightbox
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
                backdrop: freezeImage
                anchors.centerIn: parent
                width: Math.min(overlay.width - 48, Math.max(320, expandedImage.implicitWidth + 28))
                height: Math.min(overlay.height - 48, Math.max(220, expandedImage.implicitHeight + 64))
                radius: 20
                blurAmount: 1.0
                scale: previewLightbox.visible ? 1 : 0.96
                Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

                MouseArea {
                    anchors.fill: parent
                    onClicked: { }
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

        // Keyboard shortcuts help popover
        GlassChrome {
            visible: backend.helpVisible
            z: 6
            backdrop: backend.hasPreview ? freezeImage : null
            anchors.centerIn: parent
            width: 310
            height: helpCol.implicitHeight + 24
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
                }
                Label { text: qsTr("1 / C — Circle & click detection"); color: "#E8E8ED"; font.pixelSize: 12 }
                Label { text: qsTr("2 / T / H — Text highlighter"); color: "#E8E8ED"; font.pixelSize: 12 }
                Label { text: qsTr("Tab — switch Circle / Highlight"); color: "#E8E8ED"; font.pixelSize: 12 }
                Label { text: qsTr("Shift + drag — quick text highlight"); color: "#E8E8ED"; font.pixelSize: 12 }
                Label { text: qsTr("[ / ] — tighter / broader detection"); color: "#E8E8ED"; font.pixelSize: 12 }
                Label { text: qsTr("Ctrl + C — copy highlighted text or answer"); color: "#E8E8ED"; font.pixelSize: 12 }
                Label { text: qsTr("Enter — ask · Esc — dismiss"); color: "#E8E8ED"; font.pixelSize: 12 }
                Label { text: qsTr("? — toggle shortcuts"); color: "#E8E8ED"; font.pixelSize: 12 }
            }
        }
    }
}
