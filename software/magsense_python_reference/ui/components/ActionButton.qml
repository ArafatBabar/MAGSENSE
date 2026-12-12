import QtQuick
import "../theme"

Rectangle {
    id: root
    property string label: "Action"
    property color accent: Theme.primary
    property bool primary: false
    property bool active: false
    property int buttonHeight: 28
    property int fontSize: 11
    signal clicked()

    implicitHeight: buttonHeight
    implicitWidth: txt.implicitWidth + 18
    radius: Theme.radiusControl

    color: {
        if (primary) {
            return mouse.pressed ? Qt.darker(accent, 1.15)
                 : (mouse.containsMouse ? Theme.primaryFixed : accent)
        }
        if (active) {
            return mouse.containsMouse ? Theme.surfaceBright : Theme.secondaryContainer
        }
        return mouse.pressed ? Theme.surfaceContainerLowest
             : (mouse.containsMouse ? Theme.surfaceBright : Theme.surfaceContainerHigh)
    }
    border.width: primary ? 0 : 1
    border.color: active ? Qt.rgba(Theme.primary.r, Theme.primary.g, Theme.primary.b, 0.45)
                         : Theme.outlineVariant

    Behavior on color { ColorAnimation { duration: Theme.animFast } }

    Text {
        id: txt
        anchors.centerIn: parent
        text: root.label
        color: root.primary ? Theme.textOnPrimary : (root.active ? Theme.textOnSecondaryContainer : Theme.textOnSurface)
        font.family: Theme.fontSans
        font.pixelSize: root.fontSize
        font.weight: (root.primary || root.active) ? Font.DemiBold : Font.Medium
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
