import QtQuick
import "../theme"

Rectangle {
    id: card
    property bool highlighted: false
    property int cornerRadius: Theme.radiusPane
    radius: cornerRadius
    color: Theme.bgPanel
    border.width: 1
    border.color: highlighted ? Theme.borderActive : Theme.borderSubtle
}
