import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    visible: false
    width: 340
    height: drawerContent.implicitHeight + 24
    color: Theme.surfaceContainerLow
    radius: Theme.radiusControl
    border.width: 1
    border.color: Theme.outlineVariant
    z: 80

    ColumnLayout {
        id: drawerContent
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "HARDWARE & SIMULATOR SETTINGS"
                color: Theme.primary
                font.family: Theme.fontSans
                font.pixelSize: 10
                font.weight: Font.Bold
                font.letterSpacing: 0.6
                Layout.fillWidth: true
            }
            ActionButton {
                label: "✕"
                buttonHeight: 22
                onClicked: root.visible = false
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.hairlineBorder }

        // Source Mode
        Text {
            text: "ACQUISITION SOURCE"
            color: Theme.outline
            font.pixelSize: 9
            font.weight: Font.Bold
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            ActionButton {
                Layout.fillWidth: true
                label: "Simulator"
                active: dashboardVM.sourceMode === "SIM"
                onClicked: dashboardVM.selectSource("SIM", "")
            }
            ActionButton {
                Layout.fillWidth: true
                label: "STM32 USB"
                active: dashboardVM.sourceMode === "USB"
                onClicked: {
                    var txt = portBox.currentText
                    var dev = txt.split(" ")[0]
                    dashboardVM.selectSource("USB", (dev.indexOf("COM") === 0 || dev.indexOf("/dev") === 0) ? dev : "")
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            StyledComboBox {
                id: portBox
                Layout.fillWidth: true
                model: dashboardVM.usbPorts
            }
            ActionButton {
                label: "Scan"
                onClicked: dashboardVM.refresh_ports()
            }
        }

        // Sample Rate
        Text {
            text: "SAMPLING RATE"
            color: Theme.outline
            font.pixelSize: 9
            font.weight: Font.Bold
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: [50, 100, 200, 400, 500]
                delegate: ActionButton {
                    Layout.fillWidth: true
                    label: modelData + "Hz"
                    active: dashboardVM.sampleRateHz === modelData
                    onClicked: dashboardVM.setSampleRate(modelData)
                }
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.hairlineBorder }

        // Physics Simulator Parameters
        Text {
            text: "PHYSICS DIPOLE SIMULATOR"
            color: Theme.outline
            font.pixelSize: 9
            font.weight: Font.Bold
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            ActionButton {
                Layout.fillWidth: true
                label: dashboardVM.dipoleEnabled ? "Dipole: ON" : "Dipole: OFF"
                active: dashboardVM.dipoleEnabled
                onClicked: dashboardVM.setDipoleEnabled(!dashboardVM.dipoleEnabled)
            }
            ActionButton {
                Layout.fillWidth: true
                label: dashboardVM.dipoleOrbit ? "Orbit: AUTO" : "Orbit: FIXED"
                active: dashboardVM.dipoleOrbit
                onClicked: dashboardVM.setDipoleOrbit(!dashboardVM.dipoleOrbit)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: "Moment " + dashboardVM.dipoleStrength.toFixed(1) + "×"
                color: Theme.textOnSurfaceVariant
                font.family: Theme.fontMono
                font.pixelSize: 10
                Layout.preferredWidth: 86
            }
            StyledSlider {
                Layout.fillWidth: true
                from: 0.2
                to: 2.5
                value: dashboardVM.dipoleStrength
                onMoved: dashboardVM.setDipoleStrength(value)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: "AC " + dashboardVM.acAmpUt.toFixed(1) + " µT"
                color: Theme.textOnSurfaceVariant
                font.family: Theme.fontMono
                font.pixelSize: 10
                Layout.preferredWidth: 86
            }
            StyledSlider {
                Layout.fillWidth: true
                from: 0.0
                to: 25.0
                value: dashboardVM.acAmpUt
                onMoved: dashboardVM.setAcAmplitude(value)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            ActionButton {
                Layout.fillWidth: true
                label: dashboardVM.zeroed ? "Clear Zero" : "Zero Baseline"
                active: dashboardVM.zeroed
                onClicked: dashboardVM.zeroed ? dashboardVM.clearZero() : dashboardVM.zeroBaseline()
            }
            ActionButton {
                Layout.fillWidth: true
                label: "Degauss (SET)"
                onClicked: dashboardVM.degaussSensors()
            }
        }
    }
}
