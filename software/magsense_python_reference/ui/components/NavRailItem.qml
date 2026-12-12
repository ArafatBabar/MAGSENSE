import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property string icon: ""
    property string title: "2D FLUX"
    property string tooltipText: ""
    property bool active: false
    signal clicked()

    implicitHeight: 48
    radius: Theme.radiusControl
    color: active ? Theme.secondaryContainer
                  : (mouse.containsMouse ? Theme.surfaceContainerHigh : "transparent")
    border.width: active ? 1 : 0
    border.color: Qt.rgba(Theme.primary.r, Theme.primary.g, Theme.primary.b, 0.28)

    Behavior on color { ColorAnimation { duration: Theme.animFast } }
    onActiveChanged: iconCanvas.requestPaint()
    onTitleChanged: iconCanvas.requestPaint()

    ColumnLayout {
        anchors.centerIn: parent
        spacing: 3

        Canvas {
            id: iconCanvas
            Layout.alignment: Qt.AlignHCenter
            width: 18
            height: 18
            onPaint: {
                var ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                var stroke = root.active ? Theme.primary : Theme.textOnSurfaceVariant
                ctx.strokeStyle = stroke
                ctx.fillStyle = stroke
                ctx.lineWidth = 1.4
                ctx.lineCap = "round"
                ctx.lineJoin = "round"

                if (root.title === "2D FLUX") {
                    ctx.strokeRect(2.5, 2.5, 5.2, 5.2)
                    ctx.strokeRect(10.3, 2.5, 5.2, 5.2)
                    ctx.strokeRect(2.5, 10.3, 5.2, 5.2)
                    ctx.strokeRect(10.3, 10.3, 5.2, 5.2)
                } else if (root.title === "3D VOL") {
                    ctx.beginPath()
                    ctx.moveTo(9, 2)
                    ctx.lineTo(15.5, 5.5)
                    ctx.lineTo(15.5, 12.5)
                    ctx.lineTo(9, 16)
                    ctx.lineTo(2.5, 12.5)
                    ctx.lineTo(2.5, 5.5)
                    ctx.closePath()
                    ctx.moveTo(2.5, 5.5)
                    ctx.lineTo(9, 9)
                    ctx.lineTo(15.5, 5.5)
                    ctx.moveTo(9, 9)
                    ctx.lineTo(9, 16)
                    ctx.stroke()
                } else if (root.title === "SCOPE") {
                    ctx.beginPath()
                    ctx.moveTo(2, 11)
                    ctx.lineTo(5.5, 11)
                    ctx.lineTo(7.5, 4)
                    ctx.lineTo(10.5, 14)
                    ctx.lineTo(12.5, 8.5)
                    ctx.lineTo(16, 8.5)
                    ctx.stroke()
                } else if (root.title === "SPECTRAL") {
                    ctx.fillRect(3, 9, 2.6, 6)
                    ctx.fillRect(7.7, 3.5, 2.6, 11.5)
                    ctx.fillRect(12.4, 6.5, 2.6, 8.5)
                } else if (root.title === "CALIB") {
                    ctx.beginPath()
                    ctx.arc(9, 9, 5.5, 0, Math.PI * 2)
                    ctx.moveTo(9, 1.5); ctx.lineTo(9, 4.5)
                    ctx.moveTo(9, 13.5); ctx.lineTo(9, 16.5)
                    ctx.moveTo(1.5, 9); ctx.lineTo(4.5, 9)
                    ctx.moveTo(13.5, 9); ctx.lineTo(16.5, 9)
                    ctx.stroke()
                } else {
                    ctx.beginPath()
                    ctx.arc(9, 9, 6, 0, Math.PI * 2)
                    ctx.moveTo(9, 5.2)
                    ctx.lineTo(9, 9.2)
                    ctx.lineTo(11.8, 11)
                    ctx.stroke()
                }
            }
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            text: root.title
            color: root.active ? Theme.textOnSecondaryContainer : Theme.textOnSurfaceVariant
            font.family: Theme.fontSans
            font.pixelSize: 8
            font.weight: root.active ? Font.Bold : Font.Medium
            font.letterSpacing: 0.4
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
