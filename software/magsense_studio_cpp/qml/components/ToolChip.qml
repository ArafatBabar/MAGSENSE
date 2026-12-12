import QtQuick
import "../theme"

Rectangle {
    id: chip
    property string label: ""
    property bool active: false
    property bool warningTone: false
    property bool faultTone: false
    property int buttonHeight: 28
    property int fontSize: 12
    property int horizPad: 10
    property int minChipWidth: 44
    signal clicked()

    implicitWidth: Math.max(minChipWidth, lbl.implicitWidth + horizPad * 2)
    implicitHeight: buttonHeight
    radius: Theme.radiusControl
    color: {
        if (faultTone && active) return "#2A1516"
        if (warningTone && active) return Theme.warnAmberBg
        if (active) return Theme.btnActive
        return ma.containsMouse ? Theme.bgControl : Theme.btnRest
    }
    border.width: 1
    border.color: {
        if (faultTone && active) return Theme.errorRed
        if (warningTone && active) return Theme.warnAmber
        if (active) return Theme.btnBorderActive
        return ma.containsMouse ? Theme.btnBorderHover : Theme.btnBorder
    }

    Behavior on color { ColorAnimation { duration: 80; easing.type: Easing.OutQuad } }
    Behavior on border.color { ColorAnimation { duration: 80; easing.type: Easing.OutQuad } }

    Text {
        id: lbl
        anchors.centerIn: parent
        width: Math.min(implicitWidth, Math.max(0, chip.width - 8))
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignHCenter
        text: chip.label
        color: {
            if (faultTone && active) return Theme.errorRed
            if (warningTone && active) return Theme.warnAmber
            if (active) return Theme.textBright
            return ma.containsMouse ? Theme.textBright : Theme.textPrimary
        }
        font.family: Theme.fontMono
        font.pixelSize: chip.fontSize
        font.weight: active ? Font.Bold : Font.Medium
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: chip.clicked()
    }
}
