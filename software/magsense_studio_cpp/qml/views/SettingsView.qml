import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

Item {
    id: root
    property bool isMobileLandscape: false
    property bool isNarrowPortrait: false
    property bool showDock: true
    property bool mobileLogOpen: false

    readonly property var scenarioNames: [
        "uniform_field",
        "localized_src",
        "moving_src",
        "dipole_field",
        "bg_noise"
    ]

    function simScenarioLabel() {
        var idx = studioController.simScenario
        return (idx >= 0 && idx < scenarioNames.length) ? scenarioNames[idx] : "dipole_field"
    }

    function sensorAt(idx) {
        var rows = studioController.sensorRows
        if (rows && idx >= 0 && idx < rows.length) return rows[idx]
        return { index: idx, name: "S" + idx, xMm: 0, yMm: 0, bx: 0, by: 0, bz: 0, mag: 0, active: false }
    }

    // =========================================================================
    // 1. DESKTOP LAYOUT (>= 960x520) — Stitch v2 [5] config
    // =========================================================================
    ColumnLayout {
        anchors.fill: parent
        visible: !root.isMobileLandscape && !root.isNarrowPortrait
        spacing: 0

        // Compact 38px Action Strip
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 38; color: Theme.bgPanel
            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }

            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 8

                Text { text: "CFG"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                ToolChip { label: "scan_ports"; buttonHeight: 24; fontSize: 12; onClicked: studioController.refreshUsbPorts() }
                ToolChip {
                    label: studioController.hardwareActive ? "disconnect_usb" : "connect_usb"
                    active: studioController.hardwareActive
                    buttonHeight: 24; fontSize: 12
                    onClicked: studioController.hardwareActive ? studioController.exitToDisconnected() : studioController.attemptHardwareConnect()
                }
                ToolChip { label: "diag -I"; buttonHeight: 24; fontSize: 12; onClicked: studioController.runHardwareDiagnostics() }
                ToolChip { label: "degauss -Z"; buttonHeight: 24; fontSize: 12; onClicked: studioController.degaussHardware() }

                Text { text: "|"; color: Theme.borderSubtle; font.family: Theme.fontMono; font.pixelSize: 12 }
                Text {
                    text: "port=" + (studioController.selectedPort.length > 0 ? studioController.selectedPort : "AUTO") + "  state=" + studioController.connectionState
                    color: Theme.textSecondary
                    font.family: Theme.fontMono
                    font.pixelSize: 12
                }

                Item { Layout.fillWidth: true }

                ToolChip { label: "clear_log"; buttonHeight: 24; fontSize: 12; onClicked: studioController.clearTerminalLog() }
                ToolChip { label: "dock"; active: root.showDock; buttonHeight: 24; fontSize: 12; onClicked: root.showDock = !root.showDock }
            }
        }

        // Main 2-Column Engineering Config + 376px Right Dock
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 0

            RowLayout {
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 12; spacing: 12

                // LEFT COLUMN
                ColumnLayout {
                    Layout.fillWidth: true; Layout.fillHeight: true; spacing: 12

                    // Panel 1: USB Bus, Sampling & Active Sensor Mask
                    PanelCard {
                        highlighted: studioController.hardwareActive
                        Layout.fillWidth: true; Layout.preferredHeight: 330
                        ColumnLayout {
                            anchors.fill: parent; spacing: 0

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                    Text { text: "MMC5983MA BUS & SAMPLING"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 13; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "SPI · COBS V2"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12 }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 12; spacing: 10

                                RowLayout {
                                    Layout.fillWidth: true
                                    Text { text: "SAMPLE RATE (ODR)"; color: Theme.textPrimary; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Flow {
                                        spacing: 4
                                        Repeater {
                                            model: [50, 100, 200, 400, 500, 1000]
                                            delegate: ToolChip {
                                                label: modelData + "Hz"
                                                active: studioController.requestedRateHz === modelData
                                                buttonHeight: 24; fontSize: 11; horizPad: 7; minChipWidth: 44
                                                onClicked: studioController.setSampleRateHz(modelData)
                                            }
                                        }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    Text { text: "UI REFRESH FPS"; color: Theme.textPrimary; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    RowLayout {
                                        spacing: 4
                                        Repeater {
                                            model: [20, 33, 50, 60]
                                            delegate: ToolChip {
                                                label: modelData + " FPS"
                                                active: studioController.uiRefreshHz === modelData
                                                buttonHeight: 24; fontSize: 11; horizPad: 7; minChipWidth: 48
                                                onClicked: studioController.setUiRefreshHz(modelData)
                                            }
                                        }
                                    }
                                }

                                Text {
                                    text: "DETECTED SERIAL DEVICES (" + studioController.usbPorts.length + ")"
                                    color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold
                                }

                                ScrollView {
                                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                                    ColumnLayout {
                                        width: parent.width; spacing: 4
                                        Repeater {
                                            model: studioController.usbPorts
                                            delegate: ToolChip {
                                                Layout.fillWidth: true; buttonHeight: 26; fontSize: 11
                                                active: studioController.selectedPort === modelData.portName
                                                label: (modelData.isStm ? "* " : "  ") + modelData.portName + " — " + modelData.description + " [" + modelData.vidPid + "]"
                                                onClicked: studioController.selectUsbPort(modelData.portName)
                                            }
                                        }
                                        Text {
                                            visible: studioController.usbPorts.length === 0
                                            text: "No serial ports detected. Click [scan_ports] or attach Megnito USB."
                                            color: Theme.textMuted; font.family: Theme.fontMono; font.pixelSize: 11
                                        }
                                    }
                                }

                                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                                Text {
                                    text: "ACTIVE SENSOR MASK (0x" + studioController.activeMask.toString(16).toUpperCase().padStart(2, "0") + ")"
                                    color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold
                                }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 6
                                    Repeater {
                                        model: 5
                                        delegate: Rectangle {
                                            readonly property var ch: root.sensorAt(index)
                                            readonly property bool isOff: !ch.active && studioController.sourceActive
                                            Layout.fillWidth: true; height: 28; radius: Theme.radiusControl
                                            color: isOff ? "#2A1516" : (ch.active ? Theme.btnActive : Theme.bgPanelElevated)
                                            border.width: 1
                                            border.color: isOff ? Theme.errorRed : (ch.active ? Theme.btnBorderActive : Theme.borderSubtle)
                                            Text {
                                                anchors.centerIn: parent
                                                text: "S" + index + (isOff ? ":OFF" : "")
                                                color: isOff ? Theme.errorRed : (ch.active ? Theme.textBright : Theme.textMuted)
                                                font.family: Theme.fontMono; font.pixelSize: 12; font.weight: Font.Bold
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Panel 2: PCB Axis Alignment & Mode Controls
                    PanelCard {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        ColumnLayout {
                            anchors.fill: parent; spacing: 0

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                    Text { text: "PCB AXIS ALIGNMENT & HARDWARE NOTES"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 13; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: studioController.operatingMode.toUpperCase(); color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12 }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 12; spacing: 10

                                Text {
                                    text: "Select physical PCB mounting angle so aligned (Bx, By, Bz) vectors match true magnet pole & Earth compass directions:"
                                    color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; wrapMode: Text.WordWrap; Layout.fillWidth: true
                                }

                                RowLayout {
                                    Layout.fillWidth: true; spacing: 6
                                    ToolChip { Layout.fillWidth: true; label: "0: USB-C Left (Rev2)"; active: studioController.boardOrientation === 0; buttonHeight: 30; fontSize: 12; onClicked: studioController.setBoardOrientation(0) }
                                    ToolChip { Layout.fillWidth: true; label: "1: USB-C Top (Upright)"; active: studioController.boardOrientation === 1; buttonHeight: 30; fontSize: 12; onClicked: studioController.setBoardOrientation(1) }
                                    ToolChip { Layout.fillWidth: true; label: "2: Raw IC Axes"; active: studioController.boardOrientation === 2; buttonHeight: 30; fontSize: 12; onClicked: studioController.setBoardOrientation(2) }
                                }

                                RowLayout {
                                    Layout.fillWidth: true; spacing: 6
                                    Text { text: "OPERATING MODE"; color: Theme.textPrimary; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    ToolChip { label: "Stationary"; active: studioController.operatingMode === "Stationary"; buttonHeight: 26; onClicked: studioController.setOperatingMode("Stationary") }
                                    ToolChip { label: "Scanning"; active: studioController.operatingMode === "Scanning"; buttonHeight: 26; onClicked: studioController.setOperatingMode("Scanning") }
                                }

                                Item { Layout.fillHeight: true }
                                Text {
                                    text: "Note: Firmware BW Filter & Auto SET/RESET toggles are managed directly on STM32 firmware defaults (live register writes reserved for Phase 2+)."
                                    color: Theme.textMuted; font.family: Theme.fontMono; font.pixelSize: 11; wrapMode: Text.WordWrap; Layout.fillWidth: true
                                }
                            }
                        }
                    }
                }

                // RIGHT COLUMN
                ColumnLayout {
                    Layout.fillWidth: true; Layout.fillHeight: true; spacing: 12

                    // Panel 3: Zero-Offset Calibration Matrix & Live Vector Snapshots
                    PanelCard {
                        Layout.fillWidth: true; Layout.preferredHeight: 330
                        ColumnLayout {
                            anchors.fill: parent; spacing: 0

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                    Text { text: "CHANNEL VECTOR & ZERO-TARE MATRIX"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 13; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: studioController.isZeroed ? ("ZEROED (" + studioController.baselineSamples + ")") : "RAW (uT)"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12 }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 10; spacing: 6

                                RowLayout {
                                    Layout.fillWidth: true; spacing: 6
                                    Text { Layout.preferredWidth: 74; text: "CH"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                                    Text { Layout.fillWidth: true; text: "Bx"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                                    Text { Layout.fillWidth: true; text: "By"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                                    Text { Layout.fillWidth: true; text: "Bz"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                                    Text { Layout.preferredWidth: 68; text: "|B|"; horizontalAlignment: Text.AlignRight; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                                }
                                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                                Repeater {
                                    model: studioController.sensorRows
                                    delegate: Rectangle {
                                        Layout.fillWidth: true; height: 34
                                        color: index % 2 === 0 ? Theme.bgPanelElevated : Theme.bgPanel
                                        border.width: 1; border.color: !modelData.active && studioController.sourceActive ? Theme.errorRed : Theme.borderSubtle
                                        RowLayout {
                                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 6
                                            Text { Layout.preferredWidth: 74; text: "S" + modelData.index + " " + modelData.name; color: !modelData.active && studioController.sourceActive ? Theme.errorRed : Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                            Text { Layout.fillWidth: true; text: modelData.active ? Number(modelData.bx).toFixed(1) : "---"; color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 12 }
                                            Text { Layout.fillWidth: true; text: modelData.active ? Number(modelData.by).toFixed(1) : "---"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12 }
                                            Text { Layout.fillWidth: true; text: modelData.active ? Number(modelData.bz).toFixed(1) : "---"; color: Theme.textMuted; font.family: Theme.fontMono; font.pixelSize: 12 }
                                            Text { Layout.preferredWidth: 68; text: modelData.active ? Number(modelData.mag).toFixed(1) : "OFF"; horizontalAlignment: Text.AlignRight; color: !modelData.active && studioController.sourceActive ? Theme.errorRed : Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 14; font.weight: Font.Bold }
                                        }
                                    }
                                }

                                Item { Layout.fillHeight: true }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 8
                                    ToolChip { Layout.fillWidth: true; label: "[zero_all]"; active: studioController.isZeroed; buttonHeight: 28; onClicked: studioController.zeroBaseline() }
                                    ToolChip { Layout.fillWidth: true; label: "[spin_cal]"; active: studioController.compassCalibrating; warningTone: studioController.compassCalibrating; buttonHeight: 28; onClicked: studioController.toggleCompassCalibration() }
                                    ToolChip { Layout.fillWidth: true; label: "[reset_cal]"; buttonHeight: 28; onClicked: { studioController.clearBaseline(); studioController.clearCompassCalibration() } }
                                }
                            }
                        }
                    }

                    // Panel 4: Live TTY Console Log
                    PanelCard {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        ColumnLayout {
                            anchors.fill: parent; spacing: 0

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                    Text { text: "TTY CONSOLE BUFFER (/dev/ttyACM)"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 13; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "SYNCED"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 8
                                color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                                ScrollView {
                                    anchors.fill: parent; anchors.margins: 8; clip: true
                                    TextArea {
                                        readOnly: true; selectByMouse: true
                                        text: studioController.terminalLog
                                        color: Theme.textPrimary
                                        font.family: Theme.fontMono; font.pixelSize: 12
                                        background: null; wrapMode: TextArea.Wrap
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // RIGHT DOCK (376px — matching Stitch 5_config)
            Rectangle {
                visible: root.showDock
                Layout.fillHeight: true; Layout.preferredWidth: 376; color: Theme.bgPanel
                Rectangle { anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.left: parent.left; width: 1; color: Theme.borderSubtle }

                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 12; spacing: 12

                    // 1. Runtime Environment
                    PanelCard {
                        Layout.fillWidth: true; Layout.preferredHeight: 158; color: Theme.bgPanelElevated; cornerRadius: Theme.radiusControl
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 10; spacing: 6
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "RUNTIME ENVIRONMENT"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text { text: "v" + studioController.appVersion; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }
                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                            RowLayout { Layout.fillWidth: true; Text { text: "SERIAL"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 } Item { Layout.fillWidth: true } Text { text: studioController.selectedPort.length > 0 ? studioController.selectedPort : "AUTO"; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11 } }
                            RowLayout { Layout.fillWidth: true; Text { text: "ALIGN"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 } Item { Layout.fillWidth: true } Text { text: studioController.boardOrientationLabel; color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 11 } }
                            RowLayout { Layout.fillWidth: true; Text { text: "CAL_STATE"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 } Item { Layout.fillWidth: true } Text { text: studioController.compassCalibrated ? "spin_cal: OK" : "raw/uncal"; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11 } }
                            RowLayout { Layout.fillWidth: true; Text { text: "TEMP_BRD"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 } Item { Layout.fillWidth: true } Text { text: studioController.sourceActive ? (studioController.boardTempC.toFixed(1) + " °C") : "---"; color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 11 } }
                        }
                    }

                    // 2. Hard-Iron & Earth Compass
                    PanelCard {
                        Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanelElevated; cornerRadius: Theme.radiusControl
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 10; spacing: 8
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "HARD-IRON & EARTH COMPASS"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text { text: "2D/3D"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }
                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 8
                                PanelCard {
                                    Layout.fillWidth: true; Layout.preferredHeight: 60; color: Theme.bgPanel
                                    ColumnLayout {
                                        anchors.fill: parent; anchors.margins: 8; spacing: 2
                                        Text { text: "EARTH Bh"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                        Text { text: studioController.sourceActive ? (studioController.earthHorizUt.toFixed(1) + " uT") : "---"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 18; font.weight: Font.Bold }
                                    }
                                }
                                PanelCard {
                                    Layout.fillWidth: true; Layout.preferredHeight: 60; color: Theme.bgPanel
                                    ColumnLayout {
                                        anchors.fill: parent; anchors.margins: 8; spacing: 2
                                        Text { text: "HEADING"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                        Text { text: studioController.sourceActive ? (studioController.compassHeadingDeg.toFixed(1) + "°") : "---"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 18; font.weight: Font.Bold }
                                    }
                                }
                            }
                            Text {
                                text: "Rotate sensor board 360° flat away from magnets to cancel hard-iron bridge offsets."
                                color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; wrapMode: Text.WordWrap; Layout.fillWidth: true
                            }
                            Item { Layout.fillHeight: true }
                            ToolChip {
                                Layout.fillWidth: true
                                label: studioController.compassCalibrating ? ("[save_spin: " + studioController.compassCalSamples + "]") : "[run_spin_calibration]"
                                active: studioController.compassCalibrating
                                warningTone: studioController.compassCalibrating
                                buttonHeight: 32
                                onClicked: studioController.toggleCompassCalibration()
                            }
                        }
                    }

                    // 3. Compact Sim Controls
                    PanelCard {
                        Layout.fillWidth: true; Layout.preferredHeight: 116; color: Theme.bgPanelElevated; cornerRadius: Theme.radiusControl
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 10; spacing: 8
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "SIM CONTROLS"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text { text: studioController.simStrength.toFixed(2) + "x  z=" + studioController.simDipoleZMm.toFixed(0) + "mm"; color: Theme.warnAmber; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }
                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                ToolChip { Layout.fillWidth: true; label: "[z -2mm]"; buttonHeight: 28; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.max(12, studioController.simDipoleZMm - 2)) }
                                ToolChip { Layout.fillWidth: true; label: "[z +2mm]"; buttonHeight: 28; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.min(50, studioController.simDipoleZMm + 2)) }
                                ToolChip { Layout.fillWidth: true; label: "[reset]"; buttonHeight: 28; onClicked: studioController.resetSimulation() }
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // 2. MOBILE LANDSCAPE LAYOUT (880x400) — Full Desktop Feature Parity
    // =========================================================================
    Item {
        anchors.fill: parent
        visible: root.isMobileLandscape && !root.isNarrowPortrait

        RowLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 8

            // Col 1: SERIAL, SAMPLE RATE & UI FPS
            PanelCard {
                highlighted: studioController.hardwareActive
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1
                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 8; spacing: 5
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "USB & SAMPLING"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: studioController.connectionState
                            color: studioController.hardwareActive ? Theme.textBright : (studioController.simulationActive ? Theme.warnAmber : Theme.textSecondary)
                            font.family: Theme.fontMono; font.pixelSize: 10
                        }
                    }
                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                    PanelCard {
                        Layout.fillWidth: true; Layout.preferredHeight: 34; color: Theme.bgPanelElevated
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            Text { text: "PORT"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                            Item { Layout.fillWidth: true }
                            Text {
                                Layout.maximumWidth: 165; elide: Text.ElideMiddle
                                text: studioController.selectedPort.length > 0 ? studioController.selectedPort : "AUTO"
                                color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold
                            }
                        }
                    }

                    // Interactive ODR Selector
                    Text { text: "SAMPLE RATE (ODR · TARGET)"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 3
                        Repeater {
                            model: [50, 100, 200, 500, 1000]
                            delegate: ToolChip {
                                Layout.fillWidth: true
                                label: modelData >= 1000 ? "1k" : String(modelData)
                                active: studioController.requestedRateHz === modelData
                                buttonHeight: 24; fontSize: 10; horizPad: 4; minChipWidth: 28
                                onClicked: studioController.setSampleRateHz(modelData)
                            }
                        }
                    }

                    // Interactive UI FPS Selector
                    Text { text: "UI REFRESH FPS"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 4
                        Repeater {
                            model: [20, 33, 50, 60]
                            delegate: ToolChip {
                                Layout.fillWidth: true
                                label: modelData + "Hz"
                                active: studioController.uiRefreshHz === modelData
                                buttonHeight: 24; fontSize: 10; horizPad: 4; minChipWidth: 32
                                onClicked: studioController.setUiRefreshHz(modelData)
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }

                    RowLayout {
                        Layout.fillWidth: true; spacing: 4
                        ToolChip { Layout.fillWidth: true; label: "scan"; buttonHeight: 26; fontSize: 10; horizPad: 4; onClicked: studioController.refreshUsbPorts() }
                        ToolChip { Layout.fillWidth: true; label: studioController.hardwareActive ? "disc" : "conn"; active: studioController.hardwareActive; buttonHeight: 26; fontSize: 10; horizPad: 4; onClicked: studioController.hardwareActive ? studioController.exitToDisconnected() : studioController.attemptHardwareConnect() }
                        ToolChip { Layout.fillWidth: true; label: "diag -I"; buttonHeight: 26; fontSize: 10; horizPad: 4; onClicked: studioController.runHardwareDiagnostics() }
                        ToolChip { Layout.fillWidth: true; label: "deg -Z"; buttonHeight: 26; fontSize: 10; horizPad: 4; onClicked: studioController.degaussHardware() }
                    }
                }
            }

            // Col 2: ARRAY MASK, ORIENTATION, OPERATING MODE & TTY
            PanelCard {
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1
                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 8; spacing: 5
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "ARRAY & ORIENTATION"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: "0x" + studioController.activeMask.toString(16).toUpperCase().padStart(2, "0") + " (" + studioController.activeSensorsCount + "/5)"
                            color: studioController.activeSensorsCount < 5 && studioController.sourceActive ? Theme.errorRed : Theme.textBright
                            font.family: Theme.fontMono; font.pixelSize: 10
                        }
                    }
                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                    // Live S0..S4 node strip
                    RowLayout {
                        Layout.fillWidth: true; spacing: 4
                        Repeater {
                            model: 5
                            delegate: PanelCard {
                                readonly property var ch: root.sensorAt(index)
                                readonly property bool offFault: !ch.active && studioController.sourceActive
                                Layout.fillWidth: true; Layout.preferredHeight: 40
                                color: offFault ? "#261214" : Theme.bgPanelElevated
                                border.color: offFault ? Theme.errorRed : (ch.active ? Theme.borderActive : Theme.borderSubtle)
                                Column {
                                    anchors.centerIn: parent; spacing: 1
                                    Text { anchors.horizontalCenter: parent.horizontalCenter; text: "S" + index; color: offFault ? Theme.errorRed : Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                    Text { anchors.horizontalCenter: parent.horizontalCenter; text: ch.active ? Number(ch.mag).toFixed(0) : "OFF"; color: offFault ? Theme.errorRed : Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                                }
                            }
                        }
                    }

                    Text { text: "PCB AXIS ALIGNMENT"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 4
                        ToolChip { Layout.fillWidth: true; label: "USB-Left"; active: studioController.boardOrientation === 0; buttonHeight: 24; fontSize: 10; horizPad: 4; onClicked: studioController.setBoardOrientation(0) }
                        ToolChip { Layout.fillWidth: true; label: "USB-Top"; active: studioController.boardOrientation === 1; buttonHeight: 24; fontSize: 10; horizPad: 4; onClicked: studioController.setBoardOrientation(1) }
                        ToolChip { Layout.fillWidth: true; label: "Raw IC"; active: studioController.boardOrientation === 2; buttonHeight: 24; fontSize: 10; horizPad: 4; onClicked: studioController.setBoardOrientation(2) }
                    }

                    Text { text: "OPERATING MODE"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 4
                        ToolChip { Layout.fillWidth: true; label: "Stationary"; active: studioController.operatingMode === 0; buttonHeight: 24; fontSize: 10; onClicked: studioController.setOperatingMode(0) }
                        ToolChip { Layout.fillWidth: true; label: "Scanning"; active: studioController.operatingMode === 1; buttonHeight: 24; fontSize: 10; onClicked: studioController.setOperatingMode(1) }
                    }

                    Item { Layout.fillHeight: true }

                    ToolChip {
                        Layout.fillWidth: true; buttonHeight: 26; fontSize: 10
                        active: root.mobileLogOpen
                        label: "[open tty console log]"
                        onClicked: root.mobileLogOpen = !root.mobileLogOpen
                    }
                }
            }

            // Col 3: CALIBRATION & SIMULATION
            PanelCard {
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1
                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 8; spacing: 5
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "CAL & SIMULATION"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                        Item { Layout.fillWidth: true }
                        Text { text: studioController.boardTempC.toFixed(1) + "°C"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                    }
                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                    GridLayout {
                        Layout.fillWidth: true; columns: 2; columnSpacing: 4; rowSpacing: 4
                        PanelCard {
                            Layout.fillWidth: true; Layout.preferredHeight: 42; color: Theme.bgPanelElevated
                            Column { anchors.centerIn: parent; width: parent.width - 10; Text { text: "COMPASS"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 9 } Text { text: studioController.compassCalibrating ? "SPIN 360" : (studioController.compassCalibrated ? "spin_cal OK" : "raw"); color: studioController.compassCalibrated ? Theme.warnAmber : Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold; elide: Text.ElideRight; width: parent.width } }
                        }
                        PanelCard {
                            Layout.fillWidth: true; Layout.preferredHeight: 42; color: Theme.bgPanelElevated
                            Column { anchors.centerIn: parent; width: parent.width - 10; Text { text: "EARTH Bh"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 9 } Text { text: studioController.sourceActive ? (studioController.earthHorizUt.toFixed(1) + " uT") : "---"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold; elide: Text.ElideRight; width: parent.width } }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true; spacing: 4
                        ToolChip { Layout.fillWidth: true; label: studioController.isZeroed ? "clr0" : "zero"; active: studioController.isZeroed; buttonHeight: 24; fontSize: 10; horizPad: 4; onClicked: studioController.isZeroed ? studioController.clearBaseline() : studioController.zeroBaseline() }
                        ToolChip { Layout.fillWidth: true; label: studioController.compassCalibrating ? "save" : "spin"; active: studioController.compassCalibrating; warningTone: studioController.compassCalibrating; buttonHeight: 24; fontSize: 10; horizPad: 4; onClicked: studioController.toggleCompassCalibration() }
                        ToolChip { Layout.fillWidth: true; label: "rst_cal"; buttonHeight: 24; fontSize: 10; horizPad: 4; onClicked: studioController.clearCompassCalibration() }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "SIM: " + root.simScenarioLabel(); color: Theme.warnAmber; font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.Bold }
                        Item { Layout.fillWidth: true }
                        Text { text: "Z:" + studioController.simDipoleZMm.toFixed(0) + "mm"; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 10 }
                    }

                    Item { Layout.fillHeight: true }

                    RowLayout {
                        Layout.fillWidth: true; spacing: 4
                        ToolChip { Layout.fillWidth: true; label: "scen"; buttonHeight: 26; fontSize: 10; horizPad: 4; onClicked: studioController.setSimScenario((studioController.simScenario + 1) % 5) }
                        ToolChip { Layout.fillWidth: true; label: "z-2"; buttonHeight: 26; fontSize: 10; horizPad: 4; minChipWidth: 32; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.max(12, studioController.simDipoleZMm - 2)) }
                        ToolChip { Layout.fillWidth: true; label: "z+2"; buttonHeight: 26; fontSize: 10; horizPad: 4; minChipWidth: 32; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.min(50, studioController.simDipoleZMm + 2)) }
                        ToolChip { Layout.fillWidth: true; label: "rst"; buttonHeight: 26; fontSize: 10; horizPad: 4; minChipWidth: 32; onClicked: studioController.resetSimulation() }
                    }
                }
            }
        }

        // Mobile TTY Console Log Overlay
        PanelCard {
            visible: root.mobileLogOpen
            highlighted: true
            anchors.fill: parent
            anchors.margins: 12
            color: Theme.bgPanel
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 8; spacing: 6
                RowLayout {
                    Layout.fillWidth: true
                    Text { text: "TTY CONSOLE BUFFER · DIAGNOSTICS"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                    Item { Layout.fillWidth: true }
                    ToolChip { label: "clear"; buttonHeight: 24; fontSize: 10; onClicked: studioController.clearLogs() }
                    ToolChip { label: "[close]"; active: true; buttonHeight: 24; fontSize: 10; onClicked: root.mobileLogOpen = false }
                }
                Rectangle {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                    ScrollView {
                        anchors.fill: parent; anchors.margins: 6; clip: true
                        TextArea {
                            readOnly: true; selectByMouse: true
                            text: studioController.terminalLog
                            color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 11
                            background: null; wrapMode: TextArea.Wrap
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // 3. NARROW PORTRAIT FALLBACK
    // =========================================================================
    ScrollView {
        anchors.fill: parent
        visible: root.isNarrowPortrait
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width; spacing: 10
            Item { Layout.preferredHeight: 4 }
            PanelCard {
                Layout.fillWidth: true; Layout.leftMargin: 10; Layout.rightMargin: 10; Layout.preferredHeight: pCol1.implicitHeight + 16
                ColumnLayout {
                    id: pCol1; anchors.fill: parent; anchors.margins: 8; spacing: 6
                    Text { text: "SERIAL & HARDWARE"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 6
                        ToolChip { Layout.fillWidth: true; label: "scan"; onClicked: studioController.refreshUsbPorts() }
                        ToolChip { Layout.fillWidth: true; label: studioController.hardwareActive ? "disconnect" : "connect"; active: studioController.hardwareActive; onClicked: studioController.hardwareActive ? studioController.exitToDisconnected() : studioController.attemptHardwareConnect() }
                        ToolChip { Layout.fillWidth: true; label: "diag -I"; onClicked: studioController.runHardwareDiagnostics() }
                    }
                }
            }
            PanelCard {
                Layout.fillWidth: true; Layout.leftMargin: 10; Layout.rightMargin: 10; Layout.preferredHeight: pCol2.implicitHeight + 16
                ColumnLayout {
                    id: pCol2; anchors.fill: parent; anchors.margins: 8; spacing: 6
                    Text { text: "ORIENTATION & CALIBRATION"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 6
                        ToolChip { Layout.fillWidth: true; label: "USB-Left"; active: studioController.boardOrientation === 0; onClicked: studioController.setBoardOrientation(0) }
                        ToolChip { Layout.fillWidth: true; label: "USB-Top"; active: studioController.boardOrientation === 1; onClicked: studioController.setBoardOrientation(1) }
                        ToolChip { Layout.fillWidth: true; label: "Raw IC"; active: studioController.boardOrientation === 2; onClicked: studioController.setBoardOrientation(2) }
                    }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 6
                        ToolChip { Layout.fillWidth: true; label: "zero_tare"; active: studioController.isZeroed; onClicked: studioController.zeroBaseline() }
                        ToolChip { Layout.fillWidth: true; label: "spin_cal"; active: studioController.compassCalibrating; warningTone: studioController.compassCalibrating; onClicked: studioController.toggleCompassCalibration() }
                    }
                }
            }
        }
    }
}
