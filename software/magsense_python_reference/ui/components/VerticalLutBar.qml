import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property real minVal: -50.0
    property real maxVal: 150.0
    property real probeVal: 34.8
    property bool autoSpan: true
    property string paletteId: "steel"

    signal toggleAutoSpan()

    implicitWidth: 78
    color: Theme.surfaceContainer

    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: 1
        color: Theme.hairlineBorder
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6

        // Upper Limit Header
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: "UPPER LIMIT"
                color: Theme.outline
                font.family: Theme.fontSans
                font.pixelSize: 8
                font.weight: Font.Bold
                font.letterSpacing: 0.6
            }

            Rectangle {
                Layout.fillWidth: true
                height: 30
                radius: Theme.radiusSm
                color: Theme.surfaceContainerLowest
                border.width: 1
                border.color: Theme.hairlineBorder

                Text {
                    anchors.centerIn: parent
                    text: (root.maxVal >= 0 ? "+" : "") + root.maxVal.toFixed(1) + "\nµT"
                    horizontalAlignment: Text.AlignHCenter
                    color: Theme.primaryFixed
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    lineHeight: 0.95
                }
            }

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: root.autoSpan ? "AUTO" : "LOCK"
                color: root.autoSpan ? Theme.outline : Theme.primary
                font.family: Theme.fontMono
                font.pixelSize: 8
                font.weight: Font.Bold
            }
        }

        // Continuous Vertical Gradient Wedge + Ticks + Probe Pip
        Item {
            Layout.alignment: Qt.AlignHCenter
            Layout.fillHeight: true
            width: 28

            Rectangle {
                id: wedge
                anchors.fill: parent
                radius: Theme.radiusSm
                border.width: 1
                border.color: Theme.outlineVariant
                clip: true

                gradient: Gradient {
                    GradientStop {
                        position: 0.0
                        color: root.paletteId === "iron" ? "#fcfdbf" : "#ffffff"
                    }
                    GradientStop {
                        position: 0.28
                        color: root.paletteId === "iron" ? "#de4968" : (root.paletteId === "cyan" ? "#00e5ff" : "#9ecaff")
                    }
                    GradientStop {
                        position: 0.58
                        color: root.paletteId === "iron" ? "#8c2981" : (root.paletteId === "cyan" ? "#0077a8" : "#2a4869")
                    }
                    GradientStop {
                        position: 0.82
                        color: root.paletteId === "iron" ? "#3b0f70" : "#0d2335"
                    }
                    GradientStop {
                        position: 1.0
                        color: "#07090d"
                    }
                }

                // Calibrated Graticule Ticks
                Column {
                    anchors.fill: parent
                    anchors.rightMargin: 2
                    Repeater {
                        model: 9
                        delegate: Item {
                            width: parent.width
                            height: parent.height / 9
                            Rectangle {
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                width: index === 4 ? 12 : (index % 2 === 0 ? 8 : 5)
                                height: index === 4 ? 1.5 : 1
                                color: index === 4 ? Theme.primary : Theme.surfaceContainerLowest
                            }
                        }
                    }
                }
            }

            // Live Probe Pip Marker
            Rectangle {
                width: 8
                height: 8
                rotation: 45
                color: "#ffffff"
                border.width: 1
                border.color: Theme.surfaceContainerLowest
                anchors.right: wedge.right
                anchors.rightMargin: -3
                y: {
                    var span = Math.max(0.001, root.maxVal - root.minVal)
                    var frac = Math.max(0.0, Math.min(1.0, (root.probeVal - root.minVal) / span))
                    return (1.0 - frac) * (wedge.height - height)
                }
            }
        }

        // Lower Limit Footer
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: root.autoSpan ? "AUTO" : "LOCK"
                color: root.autoSpan ? Theme.outline : Theme.primary
                font.family: Theme.fontMono
                font.pixelSize: 8
                font.weight: Font.Bold
            }

            Rectangle {
                Layout.fillWidth: true
                height: 30
                radius: Theme.radiusSm
                color: Theme.surfaceContainerLowest
                border.width: 1
                border.color: Theme.hairlineBorder

                Text {
                    anchors.centerIn: parent
                    text: (root.minVal >= 0 ? "+" : "") + root.minVal.toFixed(1) + "\nµT"
                    horizontalAlignment: Text.AlignHCenter
                    color: Theme.secondary
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    lineHeight: 0.95
                }
            }

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: "LOWER LIMIT"
                color: Theme.outline
                font.family: Theme.fontSans
                font.pixelSize: 8
                font.weight: Font.Bold
                font.letterSpacing: 0.6
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: Theme.hairlineBorder
        }

        // AUTO SPAN Toggle + Span Readout
        Rectangle {
            Layout.fillWidth: true
            height: 24
            radius: Theme.radiusSm
            color: root.autoSpan ? Theme.secondaryContainer : Theme.surfaceContainerHigh
            border.width: 1
            border.color: root.autoSpan ? Theme.primary : Theme.outlineVariant

            Text {
                anchors.centerIn: parent
                text: root.autoSpan ? "AUTO SPAN" : "LOCKED"
                color: root.autoSpan ? Theme.primaryFixed : Theme.textOnSurfaceVariant
                font.family: Theme.fontSans
                font.pixelSize: 9
                font.weight: Font.Bold
                font.letterSpacing: 0.5
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.toggleAutoSpan()
            }
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            text: "Span " + Math.max(0.0, root.maxVal - root.minVal).toFixed(1) + " µT"
            color: Theme.outline
            font.family: Theme.fontMono
            font.pixelSize: 9
        }
    }
}
