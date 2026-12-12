import QtQuick
import QtQuick.Controls
import "../theme"

ComboBox {
    id: control
    implicitHeight: 28
    implicitWidth: 220

    delegate: ItemDelegate {
        width: control.width
        height: 28
        highlighted: control.highlightedIndex === index
        contentItem: Text {
            text: modelData
            color: highlighted ? Theme.primary : Theme.textOnSurface
            font.family: Theme.fontMono
            font.pixelSize: 11
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideMiddle
        }
        background: Rectangle {
            color: highlighted ? Theme.surfaceContainerHigh : Theme.surfaceContainer
        }
    }

    indicator: Text {
        x: control.width - width - 8
        y: (control.height - height) / 2
        text: "▾"
        color: Theme.primary
        font.pixelSize: 11
    }

    contentItem: Text {
        leftPadding: 8
        rightPadding: control.indicator.width + 12
        text: control.displayText
        font.family: Theme.fontMono
        font.pixelSize: 11
        color: Theme.textOnSurface
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideMiddle
    }

    background: Rectangle {
        radius: Theme.radiusSm
        color: Theme.surfaceContainerLowest
        border.width: 1
        border.color: (control.hovered || control.pressed) ? Theme.primary : Theme.outlineVariant
    }

    popup: Popup {
        y: control.height + 2
        width: control.width
        implicitHeight: contentItem.implicitHeight + 2
        padding: 1

        contentItem: ListView {
            clip: true
            implicitHeight: Math.min(200, contentHeight)
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
        }

        background: Rectangle {
            color: Theme.surfaceContainer
            border.width: 1
            border.color: Theme.outlineVariant
            radius: Theme.radiusControl
        }
    }
}
