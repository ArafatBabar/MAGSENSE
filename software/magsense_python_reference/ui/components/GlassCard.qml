import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property string title: ""
    property string subtitle: ""
    property color accentColor: Theme.primary
    property bool highlighted: false
    default property alias content: bodyColumn.data
    property alias headerExtra: headerRightSlot.data

    color: Theme.surfaceContainerLow
    radius: Theme.radiusCard
    border.width: 1
    border.color: highlighted ? Theme.primary : Theme.hairlineBorder

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 32px Instrument Panel Header Bar (DESIGN.md)
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            visible: root.title.length > 0
            color: Theme.surfaceContainer
            radius: Theme.radiusCard

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.hairlineBorder
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 8

                Rectangle {
                    width: 6
                    height: 6
                    radius: 3
                    color: root.accentColor
                }

                Text {
                    text: root.title.toUpperCase()
                    color: Theme.textOnSurface
                    font.family: Theme.fontSans
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    font.letterSpacing: 0.6
                }

                Text {
                    visible: root.subtitle.length > 0
                    text: root.subtitle
                    color: Theme.outline
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Item {
                    visible: root.subtitle.length === 0
                    Layout.fillWidth: true
                }

                RowLayout {
                    id: headerRightSlot
                    spacing: 6
                }
            }
        }

        ColumnLayout {
            id: bodyColumn
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 10
            spacing: 8
        }
    }
}
