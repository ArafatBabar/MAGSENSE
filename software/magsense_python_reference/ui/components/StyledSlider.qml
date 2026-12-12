import QtQuick
import QtQuick.Controls
import "../theme"

Slider {
    id: control
    implicitWidth: 120
    implicitHeight: 20

    background: Rectangle {
        x: control.leftPadding
        y: control.topPadding + control.availableHeight / 2 - height / 2
        implicitWidth: 120
        implicitHeight: 2
        width: control.availableWidth
        height: 2
        radius: 1
        color: Theme.outlineVariant

        Rectangle {
            width: control.visualPosition * parent.width
            height: parent.height
            color: Theme.primary
            radius: 1
        }
    }

    handle: Rectangle {
        x: control.leftPadding + control.visualPosition * (control.availableWidth - width)
        y: control.topPadding + control.availableHeight / 2 - height / 2
        implicitWidth: 8
        implicitHeight: 14
        radius: 2
        color: control.pressed ? Theme.primaryFixed : Theme.primary
        border.width: 1
        border.color: Theme.surfaceContainerLowest
    }
}
