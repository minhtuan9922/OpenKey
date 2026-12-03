import QtQuick
import QtQuick.Controls.Basic

// Square icon-only button. "tip" is both tooltip and accessible name.
Button {
    id: button
    required property var uiPalette
    property string symbol: "refresh"
    property string tip: ""
    Accessible.name: tip
    implicitWidth: 36
    implicitHeight: 36
    hoverEnabled: true
    opacity: enabled ? 1 : 0.5
    ToolTip.visible: (hovered || visualFocus) && tip.length > 0
    ToolTip.delay: 400
    ToolTip.text: tip
    background: Rectangle {
        radius: 5
        color: button.hovered && button.enabled ? button.uiPalette.hover : button.uiPalette.card
        border.width: button.visualFocus ? 2 : 1
        border.color: button.visualFocus ? button.uiPalette.accent : button.uiPalette.stroke
    }
    contentItem: Item {
        Label {
            anchors.centerIn: parent
            visible: button.symbol === "help"
            text: "?"
            font.bold: true
            color: button.uiPalette.text
        }
        Canvas {
            id: glyph
            anchors.centerIn: parent
            width: 20
            height: 20
            visible: button.symbol !== "help"
            property color ink: button.uiPalette.text
            onInkChanged: requestPaint()
            Connections { target: button; function onSymbolChanged() { glyph.requestPaint() } }
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                ctx.scale(width / 24, height / 24)
                ctx.strokeStyle = ink
                ctx.lineWidth = 1.8
                ctx.lineCap = "round"
                ctx.lineJoin = "round"
                ctx.beginPath()
                if (button.symbol === "trash") {
                    const paths = [[[4,7],[20,7]], [[9,7],[9,4],[15,4],[15,7]], [[6,7],[7,20],[17,20],[18,7]], [[10,11],[10,16]], [[14,11],[14,16]]]
                    for (const path of paths) {
                        ctx.moveTo(path[0][0], path[0][1])
                        for (let i = 1; i < path.length; ++i) ctx.lineTo(path[i][0], path[i][1])
                    }
                } else {
                    ctx.arc(12, 12, 8, -0.15 * Math.PI, 1.45 * Math.PI)
                    ctx.moveTo(8.6, 0.9)
                    ctx.lineTo(11.4, 4.1)
                    ctx.lineTo(8.2, 6.9)
                }
                ctx.stroke()
            }
        }
    }
}
