import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property string text: "READY"
    property color pillColor: Theme.primary
    property bool pulsing: false

    radius: Theme.radiusSm
    color: Theme.surfaceContainerLowest
    border.width: 1
    border.color: Qt.rgba(pillColor.r, pillColor.g, pillColor.b, 0.35)
    implicitHeight: 24
    implicitWidth: row.implicitWidth + 16

    RowLayout {
        id: row
        anchors.centerIn: parent
        spacing: 6

        Rectangle {
            width: 6
            height: 6
            radius: 3
            color: root.pillColor

            SequentialAnimation on opacity {
                running: root.pulsing
                loops: Animation.Infinite
                NumberAnimation { from: 1.0; to: 0.25; duration: 750; easing.type: Easing.InOutSine }
                NumberAnimation { from: 0.25; to: 1.0; duration: 750; easing.type: Easing.InOutSine }
            }
        }

        Text {
            text: root.text
            color: root.pillColor
            font.family: Theme.fontMono
            font.pixelSize: 10
            font.weight: Font.Bold
            font.letterSpacing: 0.5
        }
    }
}
