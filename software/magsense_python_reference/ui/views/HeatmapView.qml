import QtQuick
import QtQuick.Layouts
import MagSense.Charts 1.0
import "../theme"
import "../components"

RowLayout {
    id: root
    spacing: Theme.gapGrid

    GlassCard {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 66
        title: "2D Magnetic Field Imaging (Bicubic Interpolation)"
        subtitle: "50 × 50 mm spatial surface reconstructed from 20 mm cross array"
        accentColor: Theme.traceMag

        headerExtra: [
            ActionButton {
                label: "Component: " + heat.componentMode.toUpperCase()
                onClicked: {
                    var modes = ["mag", "z", "x", "y"]
                    var next = (modes.indexOf(heat.componentMode) + 1) % modes.length
                    heat.componentMode = modes[next]
                }
            },
            ActionButton {
                label: heat.autoScale ? "Auto Scale" : "Fixed 0-200 µT"
                active: heat.autoScale
                onClicked: heat.autoScale = !heat.autoScale
            }
        ]

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.bgInset
                radius: 8
                border.width: 1
                border.color: Theme.borderSubtle
                clip: true

                HeatmapPlotItem {
                    id: heat
                    anchors.fill: parent
                    anchors.margins: 6
                    controller: acqController
                }
            }

            LutColorBar {
                Layout.fillWidth: true
                minVal: heat.lutMin
                maxVal: heat.lutMax
            }
        }
    }

    ColumnLayout {
        Layout.fillHeight: true
        Layout.preferredWidth: 320
        spacing: Theme.gapGrid

        GlassCard {
            Layout.fillWidth: true
            Layout.preferredHeight: 280
            title: "PCB Sensor Cross Topology"
            subtitle: "Click any node to inspect"
            accentColor: Theme.accentCyan

            CrossArrayVisualizer {
                Layout.fillWidth: true
                Layout.fillHeight: true
                sensorCards: dashboardVM.sensorCards
                selectedSensor: dashboardVM.selectedSensor
                headingDeg: dashboardVM.headingDeg
                onSensorClicked: function(idx) { dashboardVM.selectSensor(idx) }
            }
        }

        KpiTile {
            Layout.fillWidth: true
            label: "SPATIAL GRADIENT |∇B|"
            value: dashboardVM.gradMagUtMm.toFixed(3)
            unit: "µT/mm"
            detail: "Peak at " + dashboardVM.peakSensorName + " (" + dashboardVM.peakMagUt.toFixed(1) + " µT)"
            accent: Theme.accentViolet
        }

        KpiTile {
            Layout.fillWidth: true
            label: "GEOMAGNETIC VECTOR"
            value: dashboardVM.headingDeg.toFixed(1)
            unit: "°"
            detail: "Inclination (Dip): " + dashboardVM.inclinationDeg.toFixed(1) + "°"
            accent: Theme.accentTeal
        }

        Item { Layout.fillHeight: true }
    }
}
