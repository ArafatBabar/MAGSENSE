import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MagSense.Charts 1.0
import "../theme"
import "../components"

ScrollView {
    id: root
    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    ColumnLayout {
        width: root.availableWidth
        spacing: Theme.gapGrid

        // ---- 1. Top Precision Telemetry KPI Row ----
        GridLayout {
            Layout.fillWidth: true
            columns: 5
            columnSpacing: Theme.gapGrid
            rowSpacing: Theme.gapGrid

            KpiTile {
                Layout.fillWidth: true
                label: "CENTER FIELD |B|"
                value: dashboardVM.centerMagUt.toFixed(2)
                unit: "µT"
                detail: "Hdg " + dashboardVM.headingDeg.toFixed(1) + "° · Dip " + dashboardVM.inclinationDeg.toFixed(1) + "°"
                accent: Theme.accentCyan
            }
            KpiTile {
                Layout.fillWidth: true
                label: "PEAK ARRAY FIELD"
                value: dashboardVM.peakMagUt.toFixed(2)
                unit: "µT"
                detail: "Peak Node: " + dashboardVM.peakSensorName
                accent: Theme.traceMag
            }
            KpiTile {
                Layout.fillWidth: true
                label: "SPATIAL GRADIENT"
                value: dashboardVM.gradMagUtMm.toFixed(3)
                unit: "µT/mm"
                detail: "40 mm Baseline Vector"
                accent: Theme.accentViolet
            }
            KpiTile {
                Layout.fillWidth: true
                label: "ACQUISITION RATE"
                value: dashboardVM.measuredHz.toFixed(1)
                unit: "Hz"
                detail: dashboardVM.activeCount + " / 5 MMC5983MA Active"
                accent: Theme.accentTeal
            }
            KpiTile {
                Layout.fillWidth: true
                label: "THERMAL · FFT PEAK"
                value: dashboardVM.boardTempC.toFixed(1)
                unit: "°C"
                detail: "Peak " + dashboardVM.peakFreqHz.toFixed(1) + " Hz · SNR " + dashboardVM.snrDb.toFixed(1) + " dB"
                accent: Theme.accentBlue
            }
        }

        // ---- 2. Main Split Viewport: Oscilloscope + Spatial Heatmap/Array ----
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 370
            spacing: Theme.gapGrid

            GlassCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 62
                title: "Live Magnetic Waveform"
                subtitle: "Channel: " + (dashboardVM.sensorCards[dashboardVM.selectedSensor] ? dashboardVM.sensorCards[dashboardVM.selectedSensor].name : "Center")
                          + "  ·  Scroll to zoom, drag to pan, double-click to reset"
                accentColor: Theme.accentCyan

                headerExtra: [
                    Text {
                        text: dashWave.cursorText
                        color: Theme.accentCyan
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        visible: dashWave.cursorText.length > 0
                    },
                    ActionButton {
                        label: dashWave.displayMode === "xyz" ? "XYZ + |B|" : "5-Sensor |B|"
                        onClicked: dashWave.displayMode = (dashWave.displayMode === "xyz" ? "array_mag" : "xyz")
                    },
                    ActionButton {
                        label: "Reset Zoom"
                        onClicked: dashWave.resetView()
                    }
                ]

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: Theme.bgInset
                    radius: 8
                    border.width: 1
                    border.color: Theme.borderSubtle
                    clip: true

                    WaveformPlotItem {
                        id: dashWave
                        anchors.fill: parent
                        anchors.margins: 4
                        controller: acqController
                        sensorIndex: dashboardVM.selectedSensor
                        windowSeconds: 8.0
                    }
                }
            }

            GlassCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 38
                title: "2D Spatial Flux & Array Geometry"
                subtitle: "20 mm Cross Interpolation (SciPy Bicubic)"
                accentColor: Theme.traceMag

                headerExtra: [
                    ActionButton {
                        label: dashHeatmap.autoScale ? "Auto LUT" : "Fixed LUT"
                        onClicked: dashHeatmap.autoScale = !dashHeatmap.autoScale
                    }
                ]

                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 6

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            color: Theme.bgInset
                            radius: 8
                            border.width: 1
                            border.color: Theme.borderSubtle
                            clip: true

                            HeatmapPlotItem {
                                id: dashHeatmap
                                anchors.fill: parent
                                anchors.margins: 4
                                controller: acqController
                            }
                        }

                        LutColorBar {
                            Layout.fillWidth: true
                            minVal: dashHeatmap.lutMin
                            maxVal: dashHeatmap.lutMax
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: 186
                        Layout.fillHeight: true
                        color: Theme.bgInset
                        radius: 8
                        border.width: 1
                        border.color: Theme.borderSubtle

                        CrossArrayVisualizer {
                            anchors.fill: parent
                            anchors.margins: 6
                            sensorCards: dashboardVM.sensorCards
                            selectedSensor: dashboardVM.selectedSensor
                            headingDeg: dashboardVM.headingDeg
                            onSensorClicked: function(idx) { dashboardVM.selectSensor(idx) }
                        }
                    }
                }
            }
        }

        // ---- 3. 5-Channel MMC5983MA Array Strip ----
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.gapGrid

            Repeater {
                model: dashboardVM.sensorCards
                delegate: SensorNodeCard {
                    Layout.fillWidth: true
                    sensorIndex: modelData.index
                    sensorName: modelData.name
                    xVal: modelData.x
                    yVal: modelData.y
                    zVal: modelData.z
                    magVal: modelData.mag
                    isOnline: modelData.active
                    selected: modelData.index === dashboardVM.selectedSensor
                    onClicked: dashboardVM.selectSensor(modelData.index)
                }
            }
        }

        // ---- 4. Physics Simulator & Quick Calibration Controls ----
        GlassCard {
            Layout.fillWidth: true
            Layout.preferredHeight: 96
            visible: dashboardVM.sourceMode === "SIM"
            title: "Physics Simulator & Instrument Quick Actions"
            subtitle: "Simulated 3D magnetic dipole + Earth background + MMC5983MA 0.4 mG noise"
            accentColor: Theme.accentBlue

            RowLayout {
                Layout.fillWidth: true
                spacing: 16

                ActionButton {
                    label: dashboardVM.dipoleEnabled ? "Dipole: ON" : "Dipole: OFF"
                    active: dashboardVM.dipoleEnabled
                    accent: Theme.accentCyan
                    onClicked: dashboardVM.setDipoleEnabled(!dashboardVM.dipoleEnabled)
                }

                ActionButton {
                    label: dashboardVM.dipoleOrbit ? "Orbit: AUTO" : "Orbit: STATIC"
                    active: dashboardVM.dipoleOrbit
                    accent: Theme.accentTeal
                    onClicked: dashboardVM.setDipoleOrbit(!dashboardVM.dipoleOrbit)
                }

                RowLayout {
                    spacing: 8
                    Text {
                        text: "Dipole Moment (" + dashboardVM.dipoleStrength.toFixed(1) + "×)"
                        color: Theme.textSecondary
                        font.family: Theme.fontSans
                        font.pixelSize: 12
                    }
                    StyledSlider {
                        from: 0.2
                        to: 2.5
                        value: dashboardVM.dipoleStrength
                        implicitWidth: 120
                        onMoved: dashboardVM.setDipoleStrength(value)
                    }
                }

                RowLayout {
                    spacing: 8
                    Text {
                        text: "AC Ripple (" + dashboardVM.acAmpUt.toFixed(1) + " µT)"
                        color: Theme.textSecondary
                        font.family: Theme.fontSans
                        font.pixelSize: 12
                    }
                    StyledSlider {
                        from: 0.0
                        to: 25.0
                        value: dashboardVM.acAmpUt
                        implicitWidth: 110
                        onMoved: dashboardVM.setAcAmplitude(value)
                    }
                }

                Item { Layout.fillWidth: true }

                ActionButton {
                    label: "Inject Offset"
                    accent: Theme.accentAmber
                    onClicked: dashboardVM.injectResidualOffset()
                }
                ActionButton {
                    label: "Degauss (SET)"
                    accent: Theme.accentCyan
                    onClicked: dashboardVM.degaussSensors()
                }
                ActionButton {
                    label: dashboardVM.zeroed ? "Clear Zero" : "Zero Baseline"
                    primary: !dashboardVM.zeroed
                    accent: dashboardVM.zeroed ? Theme.accentAmber : Theme.accentTeal
                    onClicked: dashboardVM.zeroed ? dashboardVM.clearZero() : dashboardVM.zeroBaseline()
                }
            }
        }
    }
}
