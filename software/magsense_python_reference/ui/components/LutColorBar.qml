import QtQuick
import QtQuick.Layouts
import "../theme"

RowLayout {
    id: root
    property real minVal: 0.0
    property real maxVal: 200.0
    property string unit: "µT"
    spacing: 8

    Text {
        text: root.minVal.toFixed(1) + " " + root.unit
        color: Theme.textSecondary
        font.family: Theme.fontMono
        font.pixelSize: 10
    }

    Rectangle {
        Layout.fillWidth: true
        height: 8
        radius: 4
        border.width: 1
        border.color: Theme.borderSubtle
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.00; color: "#060E22" }
            GradientStop { position: 0.25; color: "#1D4ED8" }
            GradientStop { position: 0.50; color: "#22D3EE" }
            GradientStop { position: 0.78; color: "#FBBF24" }
            GradientStop { position: 1.00; color: "#F43F5E" }
        }
    }

    Text {
        text: root.maxVal.toFixed(1) + " " + root.unit
        color: Theme.textSecondary
        font.family: Theme.fontMono
        font.pixelSize: 10
    }
}
