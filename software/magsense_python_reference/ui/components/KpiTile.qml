import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property string label: "METRIC"
    property string value: "0.00"
    property string unit: ""
    property string detail: ""
    property color accent: Theme.accentCyan

    color: Theme.bgCard
    radius: Theme.radiusCard
    border.width: 1
    border.color: Theme.borderSubtle
    implicitHeight: 92

    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 2
        radius: 1
        color: root.accent
        opacity: 0.75
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: root.label
                color: Theme.textSecondary
                font.family: Theme.fontSans
                font.pixelSize: 10
                font.weight: Font.Bold
                font.letterSpacing: 1.0
                Layout.fillWidth: true
            }
            Rectangle {
                width: 7
                height: 7
                radius: 4
                color: root.accent
            }
        }

        RowLayout {
            spacing: 6
            Layout.fillWidth: true
            Text {
                text: root.value
                color: Theme.textPrimary
                font.family: Theme.fontMono
                font.pixelSize: 22
                font.weight: Font.Bold
            }
            Text {
                text: root.unit
                color: root.accent
                font.family: Theme.fontSans
                font.pixelSize: 12
                font.weight: Font.DemiBold
                Layout.alignment: Qt.AlignBaseline
            }
        }

        Text {
            visible: root.detail.length > 0
            text: root.detail
            color: Theme.textMuted
            font.family: Theme.fontSans
            font.pixelSize: 11
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
    }
}
