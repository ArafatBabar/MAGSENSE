import QtQuick
import QtQuick.Layouts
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

            Rectangle { width: 7; height: 7; radius: 4; color: dashboardVM.zeroed ? "#34D399" : Theme.primary }

            Text {
                text: "CALIBRATION & DOMAIN NULLING"
                color: Theme.textOnSurface
                font.family: Theme.fontSans
                font.pixelSize: 12
                font.weight: Font.Bold
                font.letterSpacing: 0.6
            }

            Rectangle { width: 1; height: 14; color: Theme.hairlineBorder }

            Text {
                text: "RAW STREAM UNMODIFIED IN RECORDINGS  •  N=" + dashboardVM.baselineSamples + " BASELINE"
                color: Theme.textOnSurfaceVariant
                font.family: Theme.fontMono
                font.pixelSize: 10
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                height: 22
                width: calStatusTxt.implicitWidth + 16
                radius: Theme.radiusControl
                color: dashboardVM.zeroed ? "#0F291E" : Theme.surfaceContainerHigh
                border.width: 1
                border.color: dashboardVM.zeroed ? "#1B5E3F" : Theme.hairlineBorder

                Text {
                    id: calStatusTxt
                    anchors.centerIn: parent
                    text: dashboardVM.zeroed
                          ? "● VIEWING ZERO-TARED DELTA (RAW PRESERVED)"
                          : "● VIEWING RAW DIRECT MEASUREMENTS (UNITY)"
                    color: dashboardVM.zeroed ? "#34D399" : Theme.primaryFixed
                    font.family: Theme.fontMono
                    font.pixelSize: 9
                    font.weight: Font.Bold
                }
            }
        }
    }

    // =========================================================================
    // 2. Main Calibration Workbench
    // =========================================================================
    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0

        // LEFT: Action Deck + 3-Stage Calibration Matrix
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Action Deck
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 62
                color: Theme.surfaceContainer
                border.width: 1
                border.color: Theme.hairlineBorder

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 10

                    ActionButton {
                        label: "CAPTURE ZERO BASELINE (N=25)"
                        primary: true
                        buttonHeight: 32
                        onClicked: dashboardVM.zeroBaseline()
                    }
                    ActionButton {
                        label: "CLEAR ZERO OFFSETS"
                        buttonHeight: 32
                        onClicked: dashboardVM.clearZero()
                    }
                    ActionButton {
                        label: "DEGAUSS ARRAY (SET/RESET)"
                        buttonHeight: 32
                        onClicked: dashboardVM.degaussSensors()
                    }
                    ActionButton {
                        visible: dashboardVM.sourceMode === "SIM"
                        label: "INJECT RESIDUAL OFFSET"
                        buttonHeight: 32
                        onClicked: dashboardVM.injectResidualOffset()
                    }

                    Item { Layout.fillWidth: true }
                }
            }

            // Matrix Content: Raw Direct | Calibration Parameters (+ Std) | Corrected Output
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#07090d"

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "RAW DIRECT vs CALIBRATION PARAMETERS vs CORRECTED OUTPUT (µT)"
                            color: Theme.textOnSurface
                            font.family: Theme.fontSans
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            Layout.fillWidth: true
                        }
                        Text {
                            text: "Corrected = (Raw_Direct − Offset_Mean) × Gain (1.000)"
                            color: Theme.outline
                            font.family: Theme.fontMono
                            font.pixelSize: 10
                        }
                    }

                    // Table Header
                    Rectangle {
                        Layout.fillWidth: true
                        height: 28
                        radius: Theme.radiusSm
                        color: Theme.surfaceContainer
                        border.width: 1
                        border.color: Theme.hairlineBorder

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 10
                            Text { text: "NODE"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 9; Layout.preferredWidth: 110 }
                            Text { text: "RAW DIRECT (Bx, By, Bz | |B|)"; color: Theme.primary; font.family: Theme.fontMono; font.pixelSize: 9; Layout.fillWidth: true }
                            Text { text: "ZERO OFFSET (ΔBx, ΔBy, ΔBz ± σ)"; color: Theme.tertiary; font.family: Theme.fontMono; font.pixelSize: 9; Layout.fillWidth: true }
                            Text { text: "CORRECTED FIELD (|B| / Bz)"; color: "#34D399"; font.family: Theme.fontMono; font.pixelSize: 9; Layout.preferredWidth: 180; horizontalAlignment: Text.AlignRight }
                        }
                    }

                    Repeater {
                        model: dashboardVM.calibrationMatrix
                        delegate: Rectangle {
                            Layout.fillWidth: true
                            height: 58
                            radius: Theme.radiusControl
                            color: Theme.surfaceContainerLow
                            border.width: 1
                            border.color: Theme.hairlineBorder

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 10

                                // Node Name
                                ColumnLayout {
                                    Layout.preferredWidth: 110
                                    spacing: 2
                                    RowLayout {
                                        spacing: 6
                                        Rectangle { width: 6; height: 6; radius: 3; color: dashboardVM.zeroed ? "#34D399" : Theme.primary }
                                        Text {
                                            text: "S" + modelData.index + ": " + modelData.name
                                            color: Theme.textOnSurface
                                            font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold
                                        }
                                    }
                                    Text {
                                        text: dashboardVM.zeroed ? "TARED" : "UNITY RAW"
                                        color: dashboardVM.zeroed ? "#34D399" : Theme.outline
                                        font.family: Theme.fontMono; font.pixelSize: 8
                                    }
                                }

                                // 1. Raw Direct Measurements (Upstream Unmodified)
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        text: modelData.raw_x.toFixed(1) + ", " + modelData.raw_y.toFixed(1) + ", " + modelData.raw_z.toFixed(1) + " µT"
                                        color: Theme.primaryFixed
                                        font.family: Theme.fontMono; font.pixelSize: 11
                                    }
                                    Text {
                                        text: "DIRECT |B|_raw: " + modelData.raw_mag.toFixed(2) + " µT"
                                        color: Theme.outline
                                        font.family: Theme.fontMono; font.pixelSize: 9
                                    }
                                }

                                // 2. Active Calibration Parameters + Sample Std
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        text: (modelData.ox >= 0 ? "+" : "") + modelData.ox.toFixed(2) + ", " +
                                              (modelData.oy >= 0 ? "+" : "") + modelData.oy.toFixed(2) + ", " +
                                              (modelData.oz >= 0 ? "+" : "") + modelData.oz.toFixed(2) + " µT"
                                        color: Theme.tertiary
                                        font.family: Theme.fontMono; font.pixelSize: 11
                                    }
                                    Text {
                                        text: "Gain 1.000 | Baseline σz: ±" + modelData.std_z.toFixed(3) + " µT"
                                        color: Theme.textOnSurfaceVariant
                                        font.family: Theme.fontMono; font.pixelSize: 9
                                    }
                                }

                                // 3. Corrected Field Output
                                ColumnLayout {
                                    Layout.preferredWidth: 180
                                    spacing: 2
                                    Text {
                                        Layout.alignment: Qt.AlignRight
                                        text: modelData.cal_mag.toFixed(2) + " µT"
                                        color: dashboardVM.zeroed ? "#34D399" : Theme.textOnSurface
                                        font.family: Theme.fontMono; font.pixelSize: 13; font.weight: Font.Bold
                                    }
                                    Text {
                                        Layout.alignment: Qt.AlignRight
                                        text: "Bz_cal: " + (modelData.cal_z >= 0 ? "+" : "") + modelData.cal_z.toFixed(2) + " µT"
                                        color: Theme.textOnSurfaceVariant
                                        font.family: Theme.fontMono; font.pixelSize: 9
                                    }
                                }
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }
                }
            }
        }

        // RIGHT: Calibration Protocol & Provenance Safeguards
        Rectangle {
            Layout.preferredWidth: Math.min(315, Math.max(265, root.width * 0.22))
            Layout.fillHeight: true
            color: Theme.surfaceContainerLow
            border.width: 1
            border.color: Theme.hairlineBorder

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10

                Text {
                    text: "CALIBRATION PROVENANCE"
                    color: Theme.textOnSurface
                    font.family: Theme.fontSans
                    font.pixelSize: 10
                    font.weight: Font.Bold
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: c1.implicitHeight + 18
                    radius: Theme.radiusControl
                    color: Theme.surfaceContainer
                    border.width: 1
                    border.color: Theme.hairlineBorder
                    Text {
                        id: c1
                        anchors.fill: parent; anchors.margins: 9
                        wrapMode: Text.WordWrap
                        text: "NON-DESTRUCTIVE TARE:\nZero-tare subtracts static bias O_i in software for live display. Recorded CSV logs always write the unmodified upstream RAW stream and snapshot O_i into .meta.json."
                        color: Theme.textOnSurfaceVariant
                        font.family: Theme.fontMono; font.pixelSize: 9; lineHeight: 1.3
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: c2.implicitHeight + 18
                    radius: Theme.radiusControl
                    color: Theme.surfaceContainer
                    border.width: 1
                    border.color: Theme.hairlineBorder
                    Text {
                        id: c2
                        anchors.fill: parent; anchors.margins: 9
                        wrapMode: Text.WordWrap
                        text: "BASELINE UNCERTAINTY:\nStd dev σ is measured across the captured baseline frames (N=" + dashboardVM.baselineSamples + "). Standard error on the mean offset scales as σ/√N."
                        color: Theme.primaryFixed
                        font.family: Theme.fontMono; font.pixelSize: 9; lineHeight: 1.3
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: c3.implicitHeight + 18
                    radius: Theme.radiusControl
                    color: Theme.surfaceContainerLowest
                    border.width: 1
                    border.color: Theme.hairlineBorder
                    Text {
                        id: c3
                        anchors.fill: parent; anchors.margins: 9
                        wrapMode: Text.WordWrap
                        text: "KNOWN LIMITATION:\nPer-axis gains remain unity (1.000) and cross-axis misalignment is uncompensated until calibrated inside a 3-axis Helmholtz coil rig."
                        color: Theme.tertiary
                        font.family: Theme.fontMono; font.pixelSize: 9; lineHeight: 1.3
                    }
                }

                Item { Layout.fillHeight: true }
            }
        }
    }
}
