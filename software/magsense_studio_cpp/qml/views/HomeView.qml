import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MagSense.Native 1.0
import "../theme"
import "../components"

Item {
    id: root
    property bool isMobileLandscape: false
    property bool isNarrowPortrait: false
    property bool showDock: true
    property bool simDrawerOpen: false
    signal navigateTo(int tabIndex)

    readonly property var scenarioNames: [
        "uniform_field",
        "localized_src",
        "moving_src",
        "dipole_field",
        "bg_noise"
    ]

    function sensorAt(idx) {
        var rows = studioController.sensorRows
        if (rows && idx >= 0 && idx < rows.length) return rows[idx]
        return { index: idx, name: "S" + idx, xMm: 0, yMm: 0, bx: 0, by: 0, bz: 0, mag: 0, active: false }
    }
    readonly property var s0: sensorAt(0)
    readonly property var s1: sensorAt(1)
    readonly property var s2: sensorAt(2)
    readonly property var s3: sensorAt(3)
    readonly property var s4: sensorAt(4)

    function simScenarioLabel() {
        var idx = studioController.simScenario
        return (idx >= 0 && idx < scenarioNames.length) ? scenarioNames[idx] : "dipole_field"
    }

    // =========================================================================
    // 1. DESKTOP LAYOUT (>= 960x520)
    // =========================================================================
    ColumnLayout {
        anchors.fill: parent
        visible: !root.isMobileLandscape && !root.isNarrowPortrait
        spacing: 0

        // Compact 38px Action Strip
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            color: Theme.bgPanel

            Rectangle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                height: 1; color: Theme.borderSubtle
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12; anchors.rightMargin: 12
                spacing: 8

                Text {
                    text: "SYS"
                    color: Theme.textSecondary
                    font.family: Theme.fontSans
                    font.pixelSize: 12
                    font.weight: Font.Bold
                }

                ToolChip { label: "overview"; active: true; buttonHeight: 24; fontSize: 12 }
                ToolChip {
                    label: studioController.isZeroed ? "clear_zero" : "cal_zero"
                    active: studioController.isZeroed
                    buttonHeight: 24; fontSize: 12
                    onClicked: studioController.isZeroed ? studioController.clearBaseline() : studioController.zeroBaseline()
                }
                ToolChip {
                    label: studioController.compassCalibrating ? "save_spin" : "spin_cal"
                    active: studioController.compassCalibrating
                    warningTone: studioController.compassCalibrating
                    buttonHeight: 24; fontSize: 12
                    onClicked: studioController.toggleCompassCalibration()
                }
                ToolChip {
                    label: "self_test"
                    buttonHeight: 24; fontSize: 12
                    onClicked: studioController.runHardwareDiagnostics()
                }
                ToolChip {
                    label: "degauss"
                    buttonHeight: 24; fontSize: 12
                    onClicked: studioController.degaussHardware()
                }

                Text { text: "|"; color: Theme.borderSubtle; font.family: Theme.fontMono; font.pixelSize: 12 }

                Text {
                    text: "ALIGN: " + studioController.boardOrientationLabel + " · ODR " + studioController.requestedRateHz + "Hz · MMC5983MA x5"
                    color: Theme.textSecondary
                    font.family: Theme.fontMono
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                ToolChip {
                    label: "export_csv"
                    buttonHeight: 24; fontSize: 12
                    onClicked: studioController.exportTelemetryCsv()
                }
                ToolChip {
                    label: "dock"
                    active: root.showDock
                    buttonHeight: 24; fontSize: 12
                    onClicked: root.showDock = !root.showDock
                }
            }
        }

        // Main Workspace + Right Dock
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Left/Center Instrumentation Grid
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 12
                spacing: 12

                // TOP ROW: Array Topology Schematic (5 cols) + 5-Sensor Matrix (7 cols)
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 330
                    Layout.maximumHeight: 360
                    spacing: 12

                    // LEFT 5 COLS: 5-Sensor Cross PCB Schematic
                    PanelCard {
                        highlighted: true
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 5

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 0

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                    Text { text: "ARRAY TOPOLOGY · 40×40mm"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "PITCH 20mm"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12 }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true; Layout.fillHeight: true
                                color: Theme.bgCanvas

                                Item {
                                    anchors.centerIn: parent
                                    width: Math.min(parent.width - 16, 290)
                                    height: Math.min(parent.height - 16, 256)

                                    // Grid & Dashed Perimeter
                                    Rectangle {
                                        anchors.fill: parent; anchors.margins: 14
                                        color: "transparent"; border.width: 1; border.color: Theme.borderSubtle
                                    }
                                    Rectangle { anchors.centerIn: parent; width: parent.width - 16; height: 1; color: Theme.bgPanelElevated }
                                    Rectangle { anchors.centerIn: parent; width: 1; height: parent.height - 16; color: Theme.bgPanelElevated }
                                    // PCB Traces
                                    Rectangle { anchors.centerIn: parent; width: parent.width * 0.68; height: 2; color: Theme.btnBorder }
                                    Rectangle { anchors.centerIn: parent; width: 2; height: parent.height * 0.72; color: Theme.btnBorder }

                                    // Axis labels
                                    Text { anchors.top: parent.top; anchors.horizontalCenter: parent.horizontalCenter; text: "+Y (+20mm)"; color: Theme.textMuted; font.family: Theme.fontMono; font.pixelSize: 10 }
                                    Text { anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter; text: "-Y (-20mm)"; color: Theme.textMuted; font.family: Theme.fontMono; font.pixelSize: 10 }
                                    Text { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: "+X"; color: Theme.textMuted; font.family: Theme.fontMono; font.pixelSize: 10 }
                                    Text { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: "-X"; color: Theme.textMuted; font.family: Theme.fontMono; font.pixelSize: 10 }

                                    // S2 Top
                                    Rectangle {
                                        anchors.top: parent.top; anchors.topMargin: 18; anchors.horizontalCenter: parent.horizontalCenter
                                        width: 58; height: 38; radius: Theme.radiusControl
                                        color: Theme.bgPanelElevated
                                        border.width: 1; border.color: (root.s2.active || !studioController.sourceActive) ? Theme.borderActive : Theme.errorRed
                                        Column {
                                            anchors.centerIn: parent
                                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "S2 TOP"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.s2.active ? Number(root.s2.mag).toFixed(1) : "OFF"; color: root.s2.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 12; font.weight: Font.Bold }
                                        }
                                    }
                                    // S1 Bottom
                                    Rectangle {
                                        anchors.bottom: parent.bottom; anchors.bottomMargin: 18; anchors.horizontalCenter: parent.horizontalCenter
                                        width: 58; height: 38; radius: Theme.radiusControl
                                        color: Theme.bgPanelElevated
                                        border.width: 1; border.color: (root.s1.active || !studioController.sourceActive) ? Theme.borderActive : Theme.errorRed
                                        Column {
                                            anchors.centerIn: parent
                                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "S1 BOT"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.s1.active ? Number(root.s1.mag).toFixed(1) : "OFF"; color: root.s1.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 12; font.weight: Font.Bold }
                                        }
                                    }
                                    // S4 Left
                                    Rectangle {
                                        anchors.left: parent.left; anchors.leftMargin: 20; anchors.verticalCenter: parent.verticalCenter
                                        width: 58; height: 38; radius: Theme.radiusControl
                                        color: Theme.bgPanelElevated
                                        border.width: 1; border.color: (root.s4.active || !studioController.sourceActive) ? Theme.borderActive : Theme.errorRed
                                        Column {
                                            anchors.centerIn: parent
                                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "S4 LFT"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.s4.active ? Number(root.s4.mag).toFixed(1) : "OFF"; color: root.s4.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 12; font.weight: Font.Bold }
                                        }
                                    }
                                    // S3 Right
                                    Rectangle {
                                        anchors.right: parent.right; anchors.rightMargin: 20; anchors.verticalCenter: parent.verticalCenter
                                        width: 58; height: 38; radius: Theme.radiusControl
                                        color: Theme.bgPanelElevated
                                        border.width: 1; border.color: (root.s3.active || !studioController.sourceActive) ? Theme.borderActive : Theme.errorRed
                                        Column {
                                            anchors.centerIn: parent
                                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "S3 RGT"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.s3.active ? Number(root.s3.mag).toFixed(1) : "OFF"; color: root.s3.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 12; font.weight: Font.Bold }
                                        }
                                    }
                                    // S0 Center (Emphasized)
                                    Rectangle {
                                        anchors.centerIn: parent
                                        width: 66; height: 50; radius: Theme.radiusControl
                                        color: Theme.bgControl
                                        border.width: 2; border.color: (root.s0.active || !studioController.sourceActive) ? Theme.textBright : Theme.errorRed
                                        Column {
                                            anchors.centerIn: parent
                                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "S0 REF"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.s0.active ? Number(root.s0.mag).toFixed(1) : "---"; color: root.s0.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 14; font.weight: Font.Bold }
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 26; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                    Text {
                                        text: studioController.activeSensorsCount === 5
                                              ? "ALL 5 NODES ONLINE"
                                              : (studioController.sourceActive ? (studioController.activeSensorsCount + "/5 NODES ONLINE") : "STANDBY")
                                        color: (studioController.sourceActive && studioController.activeSensorsCount < 5) ? Theme.errorRed : Theme.textSecondary
                                        font.family: Theme.fontMono; font.pixelSize: 11
                                    }
                                    Item { Layout.fillWidth: true }
                                    Text {
                                        text: "NOISE: " + studioController.noiseRmsUt.toFixed(2) + " uT RMS"
                                        color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11
                                    }
                                }
                            }
                        }
                    }

                    // RIGHT 7 COLS: MMC5983MA Live Channel Matrix
                    PanelCard {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 7

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 0

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                    Text { text: "MMC5983MA LIVE CHANNEL MATRIX"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "ODR: " + studioController.requestedRateHz + " Hz · UNIT: uT"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12 }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.margins: 8
                                spacing: 5

                                Repeater {
                                    model: studioController.sensorRows
                                    delegate: Rectangle {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        radius: Theme.radiusControl
                                        color: index === 0 ? Theme.bgControl : Theme.bgPanelElevated
                                        border.width: 1
                                        border.color: !modelData.active && studioController.sourceActive
                                                      ? Theme.errorRed
                                                      : (index === 0 ? Theme.borderActive : Theme.borderSubtle)

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 10; anchors.rightMargin: 10
                                            spacing: 10

                                            RowLayout {
                                                Layout.preferredWidth: 108
                                                spacing: 6
                                                Rectangle {
                                                    width: 7; height: 7
                                                    color: modelData.active ? (index === 0 ? Theme.textBright : Theme.textSecondary) : (studioController.sourceActive ? Theme.errorRed : Theme.textMuted)
                                                }
                                                Text {
                                                    text: "S" + modelData.index + " " + modelData.name
                                                    color: (!modelData.active && studioController.sourceActive) ? Theme.errorRed : (index === 0 ? Theme.textBright : Theme.textPrimary)
                                                    font.family: Theme.fontSans
                                                    font.pixelSize: 13
                                                    font.weight: Font.Bold
                                                }
                                            }

                                            Text {
                                                Layout.preferredWidth: 96
                                                text: modelData.active ? (Number(modelData.mag).toFixed(1) + " uT") : "OFFLINE"
                                                color: (!modelData.active && studioController.sourceActive) ? Theme.errorRed : Theme.textBright
                                                font.family: Theme.fontDisplay
                                                font.pixelSize: 17
                                                font.weight: Font.Bold
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                text: modelData.active
                                                      ? ("Bx:" + (modelData.bx >= 0 ? "+" : "") + Number(modelData.bx).toFixed(1)
                                                         + "  By:" + (modelData.by >= 0 ? "+" : "") + Number(modelData.by).toFixed(1)
                                                         + "  Bz:" + (modelData.bz >= 0 ? "+" : "") + Number(modelData.bz).toFixed(1))
                                                      : "check SPI/CS bus"
                                                color: (!modelData.active && studioController.sourceActive) ? Theme.errorRed : (index === 0 ? Theme.textPrimary : Theme.textSecondary)
                                                font.family: Theme.fontMono
                                                font.pixelSize: 12
                                            }

                                            Text {
                                                text: "(" + Number(modelData.xMm).toFixed(0) + "," + Number(modelData.yMm).toFixed(0) + ")"
                                                color: Theme.textMuted
                                                font.family: Theme.fontMono
                                                font.pixelSize: 11
                                            }
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 26; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                    Text { text: "GRAD: " + studioController.gradMagUtMm.toFixed(2) + " uT/mm"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "PK_HOLD: " + studioController.peakHoldUt.toFixed(1) + " uT"; color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "T_BRD: " + studioController.boardTempC.toFixed(1) + "°C"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                }
                            }
                        }
                    }
                }

                // BOTTOM ROW: Hardware/Bus Diagnostics (6 cols) + Workbench Launchers & TTY Console (6 cols)
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 12

                    // LEFT 6 COLS: Hardware & Bus Diagnostics
                    PanelCard {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 0

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                    Text { text: "HARDWARE & BUS DIAGNOSTICS"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text {
                                        text: studioController.hardwareActive ? "USB_ACTIVE" : (studioController.simulationActive ? "SIM_ACTIVE" : "STANDBY")
                                        color: studioController.hardwareActive ? Theme.textBright : (studioController.simulationActive ? Theme.warnAmber : Theme.textMuted)
                                        font.family: Theme.fontMono; font.pixelSize: 12; font.weight: Font.Bold
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.margins: 8
                                spacing: 5

                                Repeater {
                                    model: [
                                        { k: "DRIVER_URI", v: studioController.hardwareActive ? ("usb://" + studioController.selectedPort) : (studioController.simulationActive ? ("sim://" + root.simScenarioLabel()) : "standby (no active link)") },
                                        { k: "FRAME_CADENCE", v: studioController.actualRateHz.toFixed(1) + " Hz · " + (studioController.actualRateHz > 0 ? (1000.0 / studioController.actualRateHz).toFixed(1) + " ms/frame" : "---") },
                                        { k: "BUS_MASK", v: "0x" + studioController.activeMask.toString(16).toUpperCase().padStart(2, "0") + " (" + studioController.activeSensorsCount + "/5 MMC5983MA)" },
                                        { k: "CRC_COBS_ERR", v: studioController.crcErrors + " CRC / " + studioController.cobsErrors + " COBS · " + studioController.totalPackets + " pkts" },
                                        { k: "LINK_QUALITY", v: studioController.linkQualityPct.toFixed(1) + "% · DROP: " + studioController.droppedPackets + (studioController.compassCalibrated ? " · spin_cal:OK" : "") }
                                    ]
                                    delegate: Rectangle {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        color: index % 2 === 0 ? Theme.bgPanelElevated : Theme.bgPanel
                                        border.width: 1; border.color: Theme.borderSubtle
                                        RowLayout {
                                            anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                                            Text { text: modelData.k; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12 }
                                            Item { Layout.fillWidth: true }
                                            Text { text: modelData.v; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 12; elide: Text.ElideRight }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // RIGHT 6 COLS: Workbench Launchers + Live TTY Console
                    PanelCard {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 0

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                    Text { text: "WORKBENCH MODULES & TTY CONSOLE"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    ToolChip { label: "clear"; buttonHeight: 20; fontSize: 10; horizPad: 6; minChipWidth: 36; onClicked: studioController.clearTerminalLog() }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.margins: 8
                                spacing: 8

                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: 2
                                    columnSpacing: 8
                                    rowSpacing: 6

                                    Repeater {
                                        model: [
                                            { tab: 1, cmd: "[2] cam2d", desc: "Thermal |B| & Signed Bz" },
                                            { tab: 2, cmd: "[3] lidar3d", desc: "3D Dipole Cloud & Fit" },
                                            { tab: 3, cmd: "[4] stream", desc: "5-Ch Scope & Ring Buffer" },
                                            { tab: 4, cmd: "[5] config", desc: "USB, Axis Align & Cal" }
                                        ]
                                        delegate: Rectangle {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 46
                                            radius: Theme.radiusControl
                                            color: launchMa.containsMouse ? Theme.bgControl : Theme.btnRest
                                            border.width: 1
                                            border.color: launchMa.containsMouse ? Theme.btnBorderHover : Theme.btnBorder
                                            Column {
                                                anchors.fill: parent; anchors.margins: 6; spacing: 2
                                                Text { text: modelData.cmd; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 12; font.weight: Font.Bold }
                                                Text { text: modelData.desc; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; elide: Text.ElideRight; width: parent.width }
                                            }
                                            MouseArea {
                                                id: launchMa
                                                anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                                onClicked: root.navigateTo(modelData.tab)
                                            }
                                        }
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    color: Theme.bgCanvas
                                    border.width: 1; border.color: Theme.borderSubtle
                                    ScrollView {
                                        anchors.fill: parent; anchors.margins: 6; clip: true
                                        TextArea {
                                            readOnly: true
                                            selectByMouse: true
                                            text: studioController.terminalLog
                                            color: Theme.textPrimary
                                            font.family: Theme.fontMono
                                            font.pixelSize: 11
                                            background: null
                                            wrapMode: TextArea.Wrap
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // RIGHT DOCK (360px)
            Rectangle {
                visible: root.showDock
                Layout.preferredWidth: 360
                Layout.fillHeight: true
                color: Theme.bgPanel

                Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: Theme.borderSubtle }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 10

                    // 1. EARTH POLE COMPASS
                    PanelCard {
                        cornerRadius: Theme.radiusControl
                        color: Theme.bgPanelElevated
                        highlighted: studioController.compassCalibrating || studioController.compassCalibrated
                        Layout.fillWidth: true
                        Layout.preferredHeight: 192

                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 10; spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "EARTH POLE COMPASS"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                ToolChip {
                                    label: studioController.compassCalibrating ? "save_360" : "spin_cal"
                                    active: studioController.compassCalibrating
                                    warningTone: studioController.compassCalibrating
                                    buttonHeight: 22; fontSize: 11; horizPad: 6; minChipWidth: 48
                                    onClicked: studioController.toggleCompassCalibration()
                                }
                                ToolChip {
                                    visible: studioController.compassCalibrated
                                    label: "clr"
                                    buttonHeight: 22; fontSize: 11; horizPad: 6; minChipWidth: 32
                                    onClicked: studioController.clearCompassCalibration()
                                }
                            }

                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                spacing: 12

                                CompassItem {
                                    Layout.preferredWidth: 138
                                    Layout.preferredHeight: 138
                                    controller: studioController
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Column {
                                        Text { text: "AZIMUTH"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                                        Text {
                                            text: studioController.sourceActive ? (studioController.compassHeadingDeg.toFixed(1) + "° " + studioController.compassCardinal) : "---"
                                            color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 22; font.weight: Font.Bold
                                        }
                                    }
                                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                                    RowLayout {
                                        Layout.fillWidth: true; spacing: 10
                                        Column {
                                            Layout.fillWidth: true
                                            Text { text: "Bh"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                                            Text { text: studioController.earthHorizUt.toFixed(1) + " uT"; color: Theme.textPrimary; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold }
                                        }
                                        Column {
                                            Layout.fillWidth: true
                                            Text { text: "Dip"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                                            Text { text: (studioController.earthDipDeg >= 0 ? "+" : "") + studioController.earthDipDeg.toFixed(1) + "°"; color: Theme.textPrimary; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 2. ARRAY PEAK SUMMARY
                    PanelCard {
                        cornerRadius: Theme.radiusControl
                        color: Theme.bgPanelElevated
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 10; spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "ARRAY PEAK SUMMARY"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text { text: "S0 REF"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }

                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                            Item { Layout.fillHeight: true }

                            Column {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignHCenter
                                spacing: 4
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: "PEAK |B|"
                                    color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: studioController.sourceActive ? studioController.formatFieldUt(studioController.peakMagUt, 1) : "---"
                                    color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 42; font.weight: Font.Bold
                                }
                                Row {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    spacing: 8
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: "CENTER |B|"
                                        color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold
                                    }
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: studioController.sourceActive ? studioController.formatFieldUt(studioController.centerMagUt, 1) : "---"
                                        color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 20; font.weight: Font.Bold
                                    }
                                }
                            }

                            Item { Layout.fillHeight: true }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2; columnSpacing: 8; rowSpacing: 8

                                Rectangle {
                                    Layout.fillWidth: true; Layout.preferredHeight: 50
                                    color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column {
                                        anchors.fill: parent; anchors.margins: 6; spacing: 2
                                        Text { text: "ACTIVE CH"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                        Text { text: studioController.activeSensorsCount + " / 5"; color: (studioController.sourceActive && studioController.activeSensorsCount < 5) ? Theme.errorRed : Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold }
                                    }
                                }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.preferredHeight: 50
                                    color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column {
                                        anchors.fill: parent; anchors.margins: 6; spacing: 2
                                        Text { text: "PEAK HOLD"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                        Text { text: studioController.peakHoldUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold }
                                    }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: studioController.resetPeakHold() }
                                }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.preferredHeight: 50
                                    color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column {
                                        anchors.fill: parent; anchors.margins: 6; spacing: 2
                                        Text { text: "NOISE FLOOR"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                        Text { text: studioController.noiseRmsUt.toFixed(2) + " uT"; color: Theme.textPrimary; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold }
                                    }
                                }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.preferredHeight: 50
                                    color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column {
                                        anchors.fill: parent; anchors.margins: 6; spacing: 2
                                        Text { text: "MCU TEMP"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                        Text { text: studioController.mcuTempC.toFixed(1) + " °C"; color: Theme.textPrimary; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold }
                                    }
                                }
                            }
                        }
                    }

                    // 3. SIM CONTROLS
                    PanelCard {
                        cornerRadius: Theme.radiusControl
                        color: Theme.bgPanelElevated
                        Layout.fillWidth: true
                        Layout.preferredHeight: 96

                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 8; spacing: 6
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "SIM CONTROLS"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text { text: root.simScenarioLabel(); color: Theme.warnAmber; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }
                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "STR: " + studioController.simStrength.toFixed(2) + "x"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                Item { Layout.fillWidth: true }
                                Text { text: "Z: " + studioController.simDipoleZMm.toFixed(1) + " mm"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                ToolChip {
                                    Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; label: "[z -2mm]"
                                    onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.max(12, studioController.simDipoleZMm - 2))
                                }
                                ToolChip {
                                    Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; label: "[z +2mm]"
                                    onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.min(50, studioController.simDipoleZMm + 2))
                                }
                                ToolChip {
                                    Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; label: "[reset]"
                                    onClicked: studioController.resetSimulation()
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // 2. MOBILE LANDSCAPE LAYOUT (880x400 target: 3 balanced columns, zero scroll)
    // =========================================================================
    Item {
        anchors.fill: parent
        visible: root.isMobileLandscape && !root.isNarrowPortrait

        RowLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 8

            // COL 1: INSTRUMENT IDENTITY & HEALTH
            PanelCard {
                highlighted: true
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1

                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 8; spacing: 6

                    RowLayout {
                        Layout.fillWidth: true; spacing: 8
                        Rectangle {
                            width: 32; height: 32; color: "#15191F"; border.width: 1; border.color: Theme.btnBorder; radius: Theme.radiusControl; clip: true
                            Image {
                                anchors.fill: parent; anchors.margins: 1
                                source: "qrc:/qml/assets/magsense_logo.png"
                                fillMode: Image.PreserveAspectFit; smooth: true; mipmap: true
                            }
                        }
                        Column {
                            Layout.fillWidth: true
                            Text { text: "MAGSENSE STUDIO"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 13; font.weight: Font.Bold }
                            Text { text: studioController.appVersion + " · 5-PT CROSS"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; elide: Text.ElideRight; width: parent.width }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                    ColumnLayout {
                        Layout.fillWidth: true; Layout.fillHeight: true; spacing: 4
                        Repeater {
                            model: [
                                { k: "ARRAY MASK", v: "0x" + studioController.activeMask.toString(16).toUpperCase().padStart(2, "0") + " (" + studioController.activeSensorsCount + "/5)", warn: false },
                                { k: "SAMPLE RATE", v: studioController.actualRateHz.toFixed(1) + " / " + studioController.requestedRateHz + " Hz", warn: false },
                                { k: "ALIGNMENT", v: studioController.boardOrientationLabel, warn: false },
                                { k: "CAL PROFILE", v: studioController.compassCalibrated ? "spin_cal: OK" : (studioController.isZeroed ? "zeroed" : "raw"), warn: studioController.compassCalibrated }
                            ]
                            delegate: Rectangle {
                                Layout.fillWidth: true; Layout.fillHeight: true
                                color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                                    Text { text: modelData.k; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                    Item { Layout.fillWidth: true }
                                    Text { text: modelData.v; color: modelData.warn ? Theme.warnAmber : Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11; elide: Text.ElideRight }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true; spacing: 4
                        ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 10; active: true; label: "[cam2d]"; onClicked: root.navigateTo(1) }
                        ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 10; label: "[diag]"; onClicked: studioController.runHardwareDiagnostics() }
                        ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 10; label: "[degauss]"; onClicked: studioController.degaussHardware() }
                        ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 10; active: studioController.compassCalibrating; warningTone: studioController.compassCalibrating; label: studioController.compassCalibrating ? "[save360]" : "[cal360]"; onClicked: studioController.toggleCompassCalibration() }
                    }
                }
            }

            // COL 2: 5-SENSOR CROSS TOPOLOGY
            PanelCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1

                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 8; spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "5-SENSOR CROSS TOPOLOGY"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                        Item { Layout.fillWidth: true }
                        Text { text: "20mm PITCH"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                    }
                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                    Item {
                        Layout.fillWidth: true; Layout.fillHeight: true

                        Rectangle { anchors.centerIn: parent; width: parent.width * 0.72; height: 2; color: Theme.btnBorder }
                        Rectangle { anchors.centerIn: parent; width: 2; height: parent.height * 0.72; color: Theme.btnBorder }

                        Rectangle {
                            anchors.top: parent.top; anchors.topMargin: 4; anchors.horizontalCenter: parent.horizontalCenter
                            width: 66; height: 34; color: Theme.bgPanelElevated; border.width: 1; border.color: (root.s2.active || !studioController.sourceActive) ? Theme.borderActive : Theme.errorRed
                            Column {
                                anchors.centerIn: parent
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: "S2 TOP"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.s2.active ? Number(root.s2.mag).toFixed(1) : "OFF"; color: root.s2.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 11; font.weight: Font.Bold }
                            }
                        }
                        Rectangle {
                            anchors.bottom: parent.bottom; anchors.bottomMargin: 4; anchors.horizontalCenter: parent.horizontalCenter
                            width: 66; height: 34; color: Theme.bgPanelElevated; border.width: 1; border.color: (root.s1.active || !studioController.sourceActive) ? Theme.borderActive : Theme.errorRed
                            Column {
                                anchors.centerIn: parent
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: "S1 BOT"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.s1.active ? Number(root.s1.mag).toFixed(1) : "OFF"; color: root.s1.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 11; font.weight: Font.Bold }
                            }
                        }
                        Rectangle {
                            anchors.left: parent.left; anchors.leftMargin: 4; anchors.verticalCenter: parent.verticalCenter
                            width: 60; height: 34; color: Theme.bgPanelElevated; border.width: 1; border.color: (root.s4.active || !studioController.sourceActive) ? Theme.borderActive : Theme.errorRed
                            Column {
                                anchors.centerIn: parent
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: "S4 L"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.s4.active ? Number(root.s4.mag).toFixed(1) : "OFF"; color: root.s4.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 11; font.weight: Font.Bold }
                            }
                        }
                        Rectangle {
                            anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter
                            width: 60; height: 34; color: Theme.bgPanelElevated; border.width: 1; border.color: (root.s3.active || !studioController.sourceActive) ? Theme.borderActive : Theme.errorRed
                            Column {
                                anchors.centerIn: parent
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: "S3 R"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.s3.active ? Number(root.s3.mag).toFixed(1) : "OFF"; color: root.s3.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 11; font.weight: Font.Bold }
                            }
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: 66; height: 42; color: Theme.btnActive; border.width: 2; border.color: (root.s0.active || !studioController.sourceActive) ? Theme.btnBorderActive : Theme.errorRed
                            Column {
                                anchors.centerIn: parent
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: "S0 CTR"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.s0.active ? Number(root.s0.mag).toFixed(1) : "---"; color: root.s0.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold }
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: "NOISE: " + studioController.noiseRmsUt.toFixed(2) + " uT · T_BRD: " + studioController.boardTempC.toFixed(1) + "°C"
                        color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11
                    }
                }
            }

            // COL 3: LIVE PEAK SUMMARY & DRAWER TRIGGER
            PanelCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1

                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 8; spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "LIVE SUMMARY"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: studioController.hardwareActive ? "USB ACTIVE" : (studioController.simulationActive ? "SIM ACTIVE" : "STANDBY")
                            color: studioController.hardwareActive ? Theme.textBright : (studioController.simulationActive ? Theme.warnAmber : Theme.textMuted)
                            font.family: Theme.fontMono; font.pixelSize: 11
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                    GridLayout {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        columns: 2; columnSpacing: 4; rowSpacing: 4

                        Rectangle {
                            Layout.fillWidth: true; Layout.fillHeight: true
                            color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                            Column {
                                anchors.centerIn: parent; width: parent.width - 12
                                Text { text: "PEAK |B|"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                Text { text: studioController.sourceActive ? studioController.formatFieldUt(studioController.peakMagUt, 1) : "---"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 18; font.weight: Font.Bold; elide: Text.ElideRight; width: parent.width }
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true; Layout.fillHeight: true
                            color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                            Column {
                                anchors.centerIn: parent; width: parent.width - 12
                                Text { text: "HEADING"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                Text { text: studioController.sourceActive ? (studioController.compassHeadingDeg.toFixed(1) + "° " + studioController.compassCardinal) : "---"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 18; font.weight: Font.Bold; elide: Text.ElideRight; width: parent.width }
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true; Layout.fillHeight: true
                            color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                            Column {
                                anchors.centerIn: parent; width: parent.width - 12
                                Text { text: "CENTER |B|"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                Text { text: studioController.sourceActive ? studioController.formatFieldUt(studioController.centerMagUt, 1) : "---"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 16; font.weight: Font.Bold; elide: Text.ElideRight; width: parent.width }
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true; Layout.fillHeight: true
                            color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                            Column {
                                anchors.centerIn: parent; width: parent.width - 12
                                Text { text: "EARTH Bh"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                Text { text: studioController.earthHorizUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 16; font.weight: Font.Bold; elide: Text.ElideRight; width: parent.width }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 38
                        color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                        Column {
                            anchors.fill: parent; anchors.margins: 5
                            Text { text: "> " + studioController.statusBanner; color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 10; elide: Text.ElideRight; width: parent.width }
                            Text { text: "PKTS: " + studioController.totalPackets + " · DROP: " + studioController.droppedPackets; color: studioController.droppedPackets > 0 ? Theme.errorRed : Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                        }
                    }

                    ToolChip {
                        Layout.fillWidth: true; buttonHeight: 26; fontSize: 11
                        active: root.simDrawerOpen
                        label: "[sim controls: " + root.simScenarioLabel() + "]"
                        onClicked: root.simDrawerOpen = !root.simDrawerOpen
                    }
                }
            }
        }

        // Mobile Landscape Sim Controls Drawer Overlay
        Rectangle {
            visible: root.simDrawerOpen
            anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
            height: 44
            color: Theme.bgPanel
            border.width: 1; border.color: Theme.borderActive
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10; spacing: 8
                Text { text: "SIM: " + root.simScenarioLabel(); color: Theme.warnAmber; font.family: Theme.fontMono; font.pixelSize: 12; font.weight: Font.Bold }
                Text { text: "STR " + studioController.simStrength.toFixed(2) + "x"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                Text { text: "Z: " + studioController.simDipoleZMm.toFixed(1) + " mm"; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 12 }
                Item { Layout.fillWidth: true }
                ToolChip { label: "[scen]"; buttonHeight: 28; fontSize: 11; onClicked: studioController.setSimScenario((studioController.simScenario + 1) % 5) }
                ToolChip { label: "[z -2]"; buttonHeight: 28; fontSize: 11; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.max(12, studioController.simDipoleZMm - 2)) }
                ToolChip { label: "[z +2]"; buttonHeight: 28; fontSize: 11; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.min(50, studioController.simDipoleZMm + 2)) }
                ToolChip { label: "[reset]"; buttonHeight: 28; fontSize: 11; onClicked: studioController.resetSimulation() }
                ToolChip { label: "[close]"; active: true; buttonHeight: 28; fontSize: 11; onClicked: root.simDrawerOpen = false }
            }
        }
    }

    // =========================================================================
    // 3. NARROW PORTRAIT FALLBACK (e.g. 412x820)
    // =========================================================================
    ScrollView {
        anchors.fill: parent
        visible: root.isNarrowPortrait
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 10

            Item { Layout.preferredHeight: 2 }

            PanelCard {
                highlighted: true
                Layout.fillWidth: true; Layout.leftMargin: 10; Layout.rightMargin: 10
                Layout.preferredHeight: pHero.implicitHeight + 20
                ColumnLayout {
                    id: pHero
                    anchors.fill: parent; anchors.margins: 10; spacing: 8
                    Text { text: "MAGSENSE STUDIO · " + studioController.connectionState; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 12; font.weight: Font.Bold }
                    Text { text: "> " + studioController.statusBanner; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 6
                        ToolChip { Layout.fillWidth: true; label: "[2] cam2d"; onClicked: root.navigateTo(1) }
                        ToolChip { Layout.fillWidth: true; label: "[3] lidar3d"; onClicked: root.navigateTo(2) }
                        ToolChip { Layout.fillWidth: true; label: "[4] stream"; onClicked: root.navigateTo(3) }
                    }
                }
            }

            PanelCard {
                Layout.fillWidth: true; Layout.leftMargin: 10; Layout.rightMargin: 10
                Layout.preferredHeight: pSum.implicitHeight + 20
                ColumnLayout {
                    id: pSum
                    anchors.fill: parent; anchors.margins: 10; spacing: 8
                    RowLayout {
                        Layout.fillWidth: true
                        Column { Layout.fillWidth: true; Text { text: "PEAK |B|"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: studioController.peakMagUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 20; font.weight: Font.Bold } }
                        Column { Layout.fillWidth: true; Text { text: "CENTER |B|"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: studioController.centerMagUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 20; font.weight: Font.Bold } }
                        Column { Layout.fillWidth: true; Text { text: "HDG"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: studioController.compassHeadingDeg.toFixed(0) + "° " + studioController.compassCardinal; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 18; font.weight: Font.Bold } }
                    }
                    Repeater {
                        model: studioController.sensorRows
                        delegate: Rectangle {
                            Layout.fillWidth: true; height: 32; color: Theme.bgPanelElevated; border.width: 1; border.color: modelData.active ? Theme.borderSubtle : Theme.errorRed
                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                                Text { text: "S" + modelData.index; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Text { text: Number(modelData.bx).toFixed(1) + "/" + Number(modelData.by).toFixed(1) + "/" + Number(modelData.bz).toFixed(1); color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; Layout.fillWidth: true }
                                Text { text: modelData.active ? (Number(modelData.mag).toFixed(1) + " uT") : "OFF"; color: modelData.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold }
                            }
                        }
                    }
                }
            }

            PanelCard {
                Layout.fillWidth: true; Layout.leftMargin: 10; Layout.rightMargin: 10
                Layout.preferredHeight: 160
                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 10; spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "TTY CONSOLE"; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                        Item { Layout.fillWidth: true }
                        ToolChip { label: "clear"; buttonHeight: 22; fontSize: 10; onClicked: studioController.clearTerminalLog() }
                    }
                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                        ScrollView {
                            anchors.fill: parent; anchors.margins: 6; clip: true
                            TextArea { readOnly: true; text: studioController.terminalLog; color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 11; background: null; wrapMode: TextArea.Wrap }
                        }
                    }
                }
            }

            Item { Layout.preferredHeight: 8 }
        }
    }
}
