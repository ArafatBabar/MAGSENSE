import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property string label: ""
    property string badge: ""
    property bool active: false
    property bool compact: false
    signal clicked()

    implicitWidth: navRow.implicitWidth + (compact ? 14 : 20)
    implicitHeight: compact ? 24 : 28
    radius: Theme.radiusControl
    color: active ? Theme.btnActive : (ma.containsMouse ? Theme.bgControl : Theme.btnRest)
    border.width: 1
    border.color: active ? Theme.btnBorderActive : (ma.containsMouse ? Theme.btnBorderHover : Theme.btnBorder)

    Behavior on color { ColorAnimation { duration: 80; easing.type: Easing.OutQuad } }
    Behavior on border.color { ColorAnimation { duration: 80; easing.type: Easing.OutQuad } }

    RowLayout {
        id: navRow
        anchors.centerIn: parent
        spacing: compact ? 4 : 6
        Text {
            text: "[" + root.badge + "]"
            color: root.active ? Theme.textBright : Theme.textSecondary
            font.family: Theme.fontMono
            font.pixelSize: compact ? 11 : 12
            font.weight: Font.Bold
        }
        Text {
            text: root.label
            color: root.active ? Theme.textBright : (ma.containsMouse ? Theme.textBright : Theme.textPrimary)
            font.family: Theme.fontMono
            font.pixelSize: compact ? 11 : 12
            font.weight: root.active ? Font.Bold : Font.Normal
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
