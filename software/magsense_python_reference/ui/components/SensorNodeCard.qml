import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property int sensorIndex: 0
    property string sensorName: "Center"
    property real xVal: 0.0
    property real yVal: 0.0
    property real zVal: 0.0
    property real magVal: 0.0
    property bool isOnline: true
    property bool selected: false
    signal clicked()

    color: selected ? Theme.bgCardElevated : (mouse.containsMouse ? "#101E38" : Theme.bgCard)
    radius: Theme.radiusCard
    border.width: 1
    border.color: selected ? Theme.accentCyan : Theme.borderSubtle
    implicitHeight: 96

    Behavior on color { ColorAnimation { duration: Theme.animFast } }
    Behavior on border.color { ColorAnimation { duration: Theme.animFast } }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 5

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Rectangle {
                width: 7
                height: 7
                radius: 4
                color: root.isOnline ? Theme.accentTeal : Theme.accentCoral
            }

            Text {
                text: root.sensorName.toUpperCase()
                color: root.selected ? Theme.accentCyan : Theme.textSecondary
                font.family: Theme.fontSans
                font.pixelSize: 11
                font.weight: Font.Bold
                font.letterSpacing: 0.8
                Layout.fillWidth: true
            }

            Text {
                text: "CH" + (root.sensorIndex + 1)
                color: Theme.textMuted
                font.family: Theme.fontMono
                font.pixelSize: 10
            }
        }

        RowLayout {
            spacing: 5
            Text {
                text: root.isOnline ? root.magVal.toFixed(2) : "ERR"
                color: Theme.textPrimary
                font.family: Theme.fontMono
                font.pixelSize: 19
                font.weight: Font.Bold
            }
            Text {
                text: "µT"
                color: Theme.traceMag
                font.family: Theme.fontSans
                font.pixelSize: 11
                font.weight: Font.DemiBold
                Layout.alignment: Qt.AlignBaseline
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: "X " + root.xVal.toFixed(1)
                color: Theme.traceX
                font.family: Theme.fontMono
                font.pixelSize: 10
                Layout.fillWidth: true
            }
            Text {
                text: "Y " + root.yVal.toFixed(1)
                color: Theme.traceY
                font.family: Theme.fontMono
                font.pixelSize: 10
                Layout.fillWidth: true
            }
            Text {
                text: "Z " + root.zVal.toFixed(1)
                color: Theme.traceZ
                font.family: Theme.fontMono
                font.pixelSize: 10
                Layout.fillWidth: true
            }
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
