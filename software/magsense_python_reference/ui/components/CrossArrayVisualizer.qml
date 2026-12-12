import QtQuick
import "../theme"

Item {
    id: root
    property var sensorCards: []
    property int selectedSensor: 0
    property real headingDeg: 0.0
    signal sensorClicked(int index)

    implicitHeight: 220
    implicitWidth: 220

    onSensorCardsChanged: canvas.requestPaint()
    onSelectedSensorChanged: canvas.requestPaint()
    onHeadingDegChanged: canvas.requestPaint()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        antialiasing: true

        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var w = width
            var h = height
            var cx = w * 0.5
            var cy = h * 0.5
            var arm = Math.min(w, h) * 0.30

            // Subtle PCB circular radar rings
            ctx.strokeStyle = "#162644"
            ctx.lineWidth = 1
            for (var rIdx = 1; rIdx <= 3; rIdx++) {
                ctx.beginPath()
                ctx.arc(cx, cy, arm * (rIdx * 0.45), 0, Math.PI * 2)
                ctx.stroke()
            }

            // Cross PCB traces
            ctx.strokeStyle = "#1E3A66"
            ctx.lineWidth = 2
            ctx.beginPath()
            ctx.moveTo(cx - arm, cy)
            ctx.lineTo(cx + arm, cy)
            ctx.moveTo(cx, cy - arm)
            ctx.lineTo(cx, cy + arm)
            ctx.stroke()

            // Compass heading vector at Center
            var rad = (root.headingDeg - 90.0) * Math.PI / 180.0
            var needleLen = arm * 0.42
            ctx.strokeStyle = "#FBBF24"
            ctx.lineWidth = 2
            ctx.beginPath()
            ctx.moveTo(cx, cy)
            ctx.lineTo(cx + Math.cos(rad) * needleLen, cy + Math.sin(rad) * needleLen)
            ctx.stroke()

            // Node coordinates: 0:Center, 1:Bottom, 2:Top, 3:Right, 4:Left
            var coords = [
                { x: cx,       y: cy,       tag: "C" },
                { x: cx,       y: cy + arm, tag: "B" },
                { x: cx,       y: cy - arm, tag: "T" },
                { x: cx + arm, y: cy,       tag: "R" },
                { x: cx - arm, y: cy,       tag: "L" }
            ]

            for (var i = 0; i < 5; i++) {
                var p = coords[i]
                var card = (root.sensorCards && root.sensorCards.length > i) ? root.sensorCards[i] : null
                var mag = card ? card.mag : 45.0
                var norm = Math.min(1.0, Math.max(0.0, mag / 180.0))

                // Outer proportional field halo
                var haloR = 15 + norm * 14
                var grad = ctx.createRadialGradient(p.x, p.y, 4, p.x, p.y, haloR)
                if (norm > 0.65) {
                    grad.addColorStop(0, "rgba(251, 191, 36, 0.55)")
                    grad.addColorStop(1, "rgba(251, 191, 36, 0.0)")
                } else {
                    grad.addColorStop(0, "rgba(34, 211, 238, 0.50)")
                    grad.addColorStop(1, "rgba(34, 211, 238, 0.0)")
                }
                ctx.fillStyle = grad
                ctx.beginPath()
                ctx.arc(p.x, p.y, haloR, 0, Math.PI * 2)
                ctx.fill()

                // Sensor IC package square
                var isSel = (i === root.selectedSensor)
                ctx.fillStyle = isSel ? "#164E63" : "#0D182E"
                ctx.strokeStyle = isSel ? "#22D3EE" : "#38BDF8"
                ctx.lineWidth = isSel ? 2.2 : 1.3
                ctx.beginPath()
                ctx.roundedRect(p.x - 13, p.y - 13, 26, 26, 5)
                ctx.fill()
                ctx.stroke()

                // Node tag
                ctx.fillStyle = "#F1F5F9"
                ctx.font = "bold 10px Consolas"
                ctx.textAlign = "center"
                ctx.textBaseline = "middle"
                ctx.fillText(p.tag, p.x, p.y)
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: function(mouse) {
            var w = width, h = height
            var cx = w * 0.5, cy = h * 0.5
            var arm = Math.min(w, h) * 0.30
            var pts = [
                [cx, cy], [cx, cy + arm], [cx, cy - arm], [cx + arm, cy], [cx - arm, cy]
            ]
            var bestIdx = 0
            var bestDist = 1e9
            for (var i = 0; i < 5; i++) {
                var dx = mouse.x - pts[i][0]
                var dy = mouse.y - pts[i][1]
                var d = dx * dx + dy * dy
                if (d < bestDist) {
                    bestDist = d
                    bestIdx = i
                }
            }
            if (bestDist < 1200) {
                root.sensorClicked(bestIdx)
            }
        }
    }
}
