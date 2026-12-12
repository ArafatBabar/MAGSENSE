import QtQuick
import "../theme"

Rectangle {
    id: root
    property var values: []
    property real peakVal: 0.0
    property real fwhmMm: 0.0

    color: Theme.surfaceContainerLowest
    radius: Theme.radiusSm
    border.width: 1
    border.color: Theme.hairlineBorder
    implicitHeight: 106

    onValuesChanged: chartCanvas.requestPaint()
    onWidthChanged: chartCanvas.requestPaint()
    onHeightChanged: chartCanvas.requestPaint()

    Canvas {
        id: chartCanvas
        anchors.fill: parent
        anchors.margins: 8
        antialiasing: true

        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var w = width
            var h = height
            if (w < 10 || h < 10) return

            // Dashed horizontal reference lines
            ctx.strokeStyle = "rgba(65, 71, 80, 0.45)"
            ctx.lineWidth = 0.8
            ctx.setLineDash([3, 3])
            for (var r = 1; r <= 3; r++) {
                var ry = (h * r) / 4.0
                ctx.beginPath()
                ctx.moveTo(0, ry)
                ctx.lineTo(w, ry)
                ctx.stroke()
            }
            ctx.setLineDash([])

            var vals = root.values
            if (!vals || vals.length < 2) return

            var lo = vals[0], hi = vals[0]
            var peakIdx = 0
            for (var i = 1; i < vals.length; i++) {
                if (vals[i] < lo) lo = vals[i]
                if (vals[i] > hi) {
                    hi = vals[i]
                    peakIdx = i
                }
            }
            var span = Math.max(1e-3, hi - lo)
            var padTop = 14
            var padBot = 10
            var usableH = Math.max(10, h - padTop - padBot)

            // FWHM half-max guide
            var halfY = padTop + usableH * 0.5
            ctx.strokeStyle = "rgba(158, 202, 255, 0.65)"
            ctx.lineWidth = 1.0
            ctx.setLineDash([3, 3])
            ctx.beginPath()
            ctx.moveTo(w * 0.15, halfY)
            ctx.lineTo(w * 0.85, halfY)
            ctx.stroke()
            ctx.setLineDash([])

            // Smooth profile curve in #feb960 tertiary amber
            ctx.strokeStyle = "#feb960"
            ctx.lineWidth = 2.0
            ctx.beginPath()
            for (var k = 0; k < vals.length; k++) {
                var x = (k / (vals.length - 1)) * w
                var y = padTop + (1.0 - (vals[k] - lo) / span) * usableH
                if (k === 0) ctx.moveTo(x, y)
                else ctx.lineTo(x, y)
            }
            ctx.stroke()

            // Peak dot + label
            var px = (peakIdx / (vals.length - 1)) * w
            var py = padTop + (1.0 - (vals[peakIdx] - lo) / span) * usableH
            ctx.fillStyle = "#feb960"
            ctx.beginPath()
            ctx.arc(px, py, 3, 0, Math.PI * 2)
            ctx.fill()

            ctx.font = "bold 9px Consolas"
            ctx.textAlign = (px > w * 0.72) ? "right" : ((px < w * 0.28) ? "left" : "center")
            ctx.fillText((hi >= 0 ? "+" : "") + hi.toFixed(2) + " µT", px, Math.max(9, py - 5))
        }
    }

    Rectangle {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 6
        radius: Theme.radiusSm
        color: Qt.rgba(Theme.surfaceContainerHigh.r, Theme.surfaceContainerHigh.g, Theme.surfaceContainerHigh.b, 0.9)
        border.width: 1
        border.color: Theme.hairlineBorder
        width: fwhmText.implicitWidth + 10
        height: 16

        Text {
            id: fwhmText
            anchors.centerIn: parent
            text: "FWHM: " + root.fwhmMm.toFixed(1) + " mm"
            color: Theme.primaryFixed
            font.family: Theme.fontMono
            font.pixelSize: 9
        }
    }
}
