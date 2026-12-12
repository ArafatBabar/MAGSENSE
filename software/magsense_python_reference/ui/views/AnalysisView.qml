import QtQuick
import QtQuick.Layouts
import MagSense.Charts 1.0
import "../theme"
import "../components"

ColumnLayout {
    id: root
    spacing: 0

    // =========================================================================
    // 1. Sub-Header Instrumentation Banner (38 px)
    // =========================================================================
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 38
        color: Theme.surfaceContainerLow
        border.width: 1
        border.color: Theme.hairlineBorder

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 12
            spacing: 10

            Rectangle { width: 7; height: 7; radius: 4; color: Theme.primary }

            Text {
                text: "SPECTRAL & FFT ANALYSIS"
                color: Theme.textOnSurface
                font.family: Theme.fontSans
                font.pixelSize: 12
                font.weight: Font.Bold
                font.letterSpacing: 0.6
            }

            Rectangle { width: 1; height: 14; color: Theme.hairlineBorder }

            Text {
                text: "fs: " + fftPlot.sampleRateHz.toFixed(1) + " Hz (Nyq " + fftPlot.nyquistHz.toFixed(1) + " Hz)  •  Δf: " +
                      fftPlot.freqResHz.toFixed(3) + " Hz  •  ENBW: " + fftPlot.enbwHz.toFixed(3) + " Hz"
                color: Theme.textOnSurfaceVariant
                font.family: Theme.fontMono
                font.pixelSize: 10
            }

            Rectangle {
                height: 20
                width: specProv.implicitWidth + 12
                radius: Theme.radiusControl
                color: Theme.surfaceContainerHigh
                border.width: 1
                border.color: Theme.hairlineBorder
                visible: root.width >= 1220
                Text {
                    id: specProv
                    anchors.centerIn: parent
                    text: "● FFT OF DIRECT SAMPLES (DC DETRENDED)"
                    color: Theme.secondary
                    font.family: Theme.fontMono
                    font.pixelSize: 9
                    font.weight: Font.Bold
                }
            }

            Item { Layout.fillWidth: true }

            // Axis component switcher
            RowLayout {
                spacing: 2
                Repeater {
                    model: [
                        { id: "mag", lbl: "|B|" },
                        { id: "x",   lbl: "Bx" },
                        { id: "y",   lbl: "By" },
                        { id: "z",   lbl: "Bz" }
                    ]
                    delegate: ActionButton {
                        label: modelData.lbl
                        active: fftPlot.componentMode === modelData.id
                        buttonHeight: 22
                        fontSize: 9
                        onClicked: fftPlot.componentMode = modelData.id
                    }
                }
            }

            ActionButton {
                label: fftPlot.logDb ? "SCALE: dBµT" : "SCALE: LIN"
                active: fftPlot.logDb
                buttonHeight: 22
                fontSize: 9
                onClicked: fftPlot.logDb = !fftPlot.logDb
            }

            ActionButton {
                label: "AUTO-RANGE"
                primary: true
                buttonHeight: 22
                fontSize: 9
                onClicked: fftPlot.resetView()
            }
        }
    }

    // =========================================================================
    // 2. Main Split Stage (Spectrum Canvas | Processing & Sensor Dock)
    // =========================================================================
    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0

        // LEFT: KPI Strip + Dark-Obsidian Spectrum Viewport
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Top Compact Telemetry Metric Bar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 62
                color: Theme.surfaceContainer
                border.width: 1
                border.color: Theme.hairlineBorder

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 8

                    Repeater {
                        model: [
                            { lbl: "DOMINANT PEAK",     val: fftPlot.peakFreqHz.toFixed(2) + " Hz", col: Theme.tertiary,      sub: fftPlot.windowName + " " + fftPlot.sampleCount + "-pt rFFT" },
                            { lbl: "PEAK (" + fftPlot.scaleUnit + ")", val: fftPlot.peakAmpUt.toFixed(3) + " " + fftPlot.scaleUnit, col: Theme.primary, sub: fftPlot.amplitudeScale === "peak" ? "CG Corrected 2/(N·CG)" : (fftPlot.amplitudeScale === "rms" ? "RMS = 0-Peak / √2" : "Power Density √PSD") },
                            { lbl: "IN-BAND SNR",       val: fftPlot.snrDb.toFixed(1) + " dB",       col: "#34D399",           sub: "Signal Lobe / Noise Power" },
                            { lbl: "MEDIAN NOISE FLOOR",val: fftPlot.noiseFloorUt.toFixed(3) + " " + fftPlot.scaleUnit, col: Theme.primaryFixed, sub: "ENBW " + fftPlot.enbwHz.toFixed(3) + " Hz" }
                        ]
                        delegate: Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            radius: Theme.radiusControl
                            color: Theme.surfaceContainerLowest
                            border.width: 1
                            border.color: Theme.hairlineBorder

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                anchors.topMargin: 5
                                anchors.bottomMargin: 5
                                spacing: 1
                                Text { text: modelData.lbl; color: Theme.outline; font.family: Theme.fontSans; font.pixelSize: 8; font.weight: Font.Bold }
                                Text { text: modelData.val; color: modelData.col; font.family: Theme.fontMono; font.pixelSize: 14; font.weight: Font.Bold }
                                Text { text: modelData.sub; color: Theme.textOnSurfaceVariant; font.family: Theme.fontMono; font.pixelSize: 8 }
                            }
                        }
                    }
                }
            }

            // Full-Size Spectrum Plot Area
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#07090d"
                clip: true

                SpectrumPlotItem {
                    id: fftPlot
                    anchors.fill: parent
                    anchors.margins: 6
                    controller: acqController
                    sensorIndex: dashboardVM.selectedSensor
                }

                // Top-Right Frequency Cursor Pill
                Rectangle {
                    visible: fftPlot.cursorText.length > 0
                    anchors.right: parent.right
                    anchors.rightMargin: 14
                    anchors.top: parent.top
                    anchors.topMargin: 10
                    height: 22
                    width: curTxt.implicitWidth + 14
                    radius: Theme.radiusControl
                    color: Qt.rgba(Theme.surfaceContainerLow.r, Theme.surfaceContainerLow.g, Theme.surfaceContainerLow.b, 0.88)
                    border.width: 1
                    border.color: Theme.hairlineBorder
                    Text {
                        id: curTxt
                        anchors.centerIn: parent
                        text: fftPlot.cursorText
                        color: Theme.primaryFixed
                        font.family: Theme.fontMono
                        font.pixelSize: 9
                    }
                }
            }
        }

        // RIGHT: Processing Parameters & Analyzed Sensor Node Dock (305 px)
        Rectangle {
            Layout.preferredWidth: Math.min(320, Math.max(270, root.width * 0.23))
            Layout.fillHeight: true
            color: Theme.surfaceContainerLow
            border.width: 1
            border.color: Theme.hairlineBorder

            Flickable {
                anchors.fill: parent
                contentHeight: specSideCol.implicitHeight + 20
                clip: true

                ColumnLayout {
                    id: specSideCol
                    width: parent.width - 20
                    x: 10; y: 10
                    spacing: 10

                    // Window & Amplitude Scaling Settings Card
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: procCol.implicitHeight + 16
                        radius: Theme.radiusCard
                        color: Theme.surfaceContainer
                        border.width: 1
                        border.color: Theme.hairlineBorder

                        ColumnLayout {
                            id: procCol
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 6

                            Text {
                                text: "FFT PROCESSING SETTINGS"
                                color: Theme.textOnSurface
                                font.family: Theme.fontSans
                                font.pixelSize: 10
                                font.weight: Font.Bold
                            }

                            Text { text: "WINDOW FUNCTION"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 8 }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Repeater {
                                    model: [
                                        { id: "hann",     lbl: "HANN" },
                                        { id: "blackman", lbl: "BLACKMAN" },
                                        { id: "hamming",  lbl: "HAMMING" },
                                        { id: "rect",     lbl: "RECT" }
                                    ]
                                    delegate: ActionButton {
                                        Layout.fillWidth: true
                                        label: modelData.lbl
                                        active: fftPlot.windowType === modelData.id
                                        buttonHeight: 22
                                        fontSize: 8
                                        onClicked: fftPlot.windowType = modelData.id
                                    }
                                }
                            }

                            Text { text: "AMPLITUDE SCALING"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 8 }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Repeater {
                                    model: [
                                        { id: "peak", lbl: "0-PEAK µT" },
                                        { id: "rms",  lbl: "RMS µT" },
                                        { id: "asd",  lbl: "ASD µT/√Hz" }
                                    ]
                                    delegate: ActionButton {
                                        Layout.fillWidth: true
                                        label: modelData.lbl
                                        active: fftPlot.amplitudeScale === modelData.id
                                        buttonHeight: 22
                                        fontSize: 8
                                        onClicked: fftPlot.amplitudeScale = modelData.id
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                height: 34
                                radius: Theme.radiusSm
                                color: Theme.surfaceContainerLowest
                                border.width: 1
                                border.color: Theme.hairlineBorder
                                Text {
                                    anchors.centerIn: parent
                                    text: "fs=" + fftPlot.sampleRateHz.toFixed(1) + "Hz | N=" + fftPlot.sampleCount +
                                          " | Δf=" + fftPlot.freqResHz.toFixed(3) + "Hz"
                                    color: Theme.primaryFixed
                                    font.family: Theme.fontMono
                                    font.pixelSize: 9
                                }
                            }
                        }
                    }

                    Text {
                        text: "ANALYZED SENSOR NODE (DIRECT)"
                        color: Theme.textOnSurface
                        font.family: Theme.fontSans
                        font.pixelSize: 10
                        font.weight: Font.Bold
                    }

                    Repeater {
                        model: dashboardVM.sensorCards
                        delegate: Rectangle {
                            Layout.fillWidth: true
                            height: 48
                            radius: Theme.radiusControl
                            property bool isSel: modelData.index === dashboardVM.selectedSensor
                            color: isSel ? Theme.surfaceContainerHigh : Theme.surfaceContainer
                            border.width: 1
                            border.color: isSel ? Theme.primary : Theme.hairlineBorder

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8

                                Rectangle { width: 7; height: 7; radius: 4; color: isSel ? Theme.primary : Theme.outline }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Text {
                                        text: "S" + modelData.index + ": " + modelData.name
                                        color: Theme.textOnSurface
                                        font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold
                                    }
                                    Text {
                                        text: "X:" + modelData.x.toFixed(0) + " Y:" + modelData.y.toFixed(0) + " Z:" + modelData.z.toFixed(0) + " µT"
                                        color: Theme.textOnSurfaceVariant; font.family: Theme.fontMono; font.pixelSize: 9
                                    }
                                }

                                Text {
                                    text: modelData.mag.toFixed(1) + " µT"
                                    color: isSel ? Theme.primary : Theme.primaryFixed
                                    font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: dashboardVM.selectSensor(modelData.index)
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: noteTxt.implicitHeight + 16
                        radius: Theme.radiusControl
                        color: Theme.surfaceContainerLowest
                        border.width: 1
                        border.color: Theme.hairlineBorder

                        Text {
                            id: noteTxt
                            anchors.fill: parent
                            anchors.margins: 8
                            wrapMode: Text.WordWrap
                            text: "DETRENDING & ACCURACY:\nMean DC offset is subtracted prior to windowing; bin 0 is muted. Peak/RMS spectra use exact coherent-gain weighting so pure tones read accurately."
                            color: Theme.textOnSurfaceVariant
                            font.family: Theme.fontMono
                            font.pixelSize: 8
                            lineHeight: 1.25
                        }
                    }
                }
            }
        }
    }
}
