import QtQuick
import QtQuick.Effects

// Diffused glass: blur backdrop when available, otherwise a neutral dark wash (live mode).
Item {
    id: root

    property Item backdrop
    property real radius: 20
    property real blurAmount: 1.0
    property real blurMax: 72
    property real shadowBlur: 28
    property real shadowY: 8
    readonly property bool canBlur: backdrop !== null && backdrop.width > 0

    default property alias content: contentItem.data

    RectangularShadow {
        anchors.fill: frost
        anchors.margins: -1
        radius: root.radius + 1
        blur: root.shadowBlur
        offset: Qt.vector2d(0, root.shadowY)
        color: "#4D000000"
        z: -1
    }

    Item {
        id: frost
        anchors.fill: parent
        clip: false

        // Live / no-backdrop fallback — neutral, no white rim.
        Rectangle {
            anchors.fill: parent
            radius: root.radius
            visible: !root.canBlur
            color: "#99141418"
        }

        ShaderEffectSource {
            id: grab
            anchors.fill: parent
            visible: false
            live: true
            hideSource: false
            sourceItem: root.canBlur ? root.backdrop : null
            sourceRect: root.canBlur
                ? Qt.rect(root.x - root.backdrop.x, root.y - root.backdrop.y, root.width, root.height)
                : Qt.rect(0, 0, 1, 1)
        }

        Item {
            id: roundMask
            anchors.fill: parent
            visible: false
            layer.enabled: true
            layer.smooth: true
            Rectangle {
                anchors.fill: parent
                radius: root.radius
                color: "#FFFFFF"
            }
        }

        MultiEffect {
            anchors.fill: parent
            visible: root.canBlur
            source: grab
            blurEnabled: true
            blur: root.blurAmount
            blurMax: root.blurMax
            blurMultiplier: 1.0
            autoPaddingEnabled: false
            maskEnabled: true
            maskSource: roundMask
            saturation: 0.0
            brightness: 0.0
            contrast: 0.0
        }

        Item {
            id: contentItem
            anchors.fill: parent
            z: 1
        }
    }
}
