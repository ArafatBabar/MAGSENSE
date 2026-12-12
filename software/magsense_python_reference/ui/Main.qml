import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "theme"
import "components"
import "views"

ApplicationWindow {
    id: win
    width: 1480
    height: 920
    minimumWidth: 1120
    minimumHeight: 700
    visible: true
    title: "MagSense Studio — Precision Magnetic Instrumentation"
    color: Theme.surfaceContainerLowest

    onClosing: acqController.shutdown()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // =====================================================================
        // 1. TOP GLOBAL INSTRUMENTATION HEADER BAR (40 px)
        // =====================================================================
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            color: Theme.surfaceContainerLowest
            z: 50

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

                // Left: Brand + Hardware Descriptor
                RowLayout {
                    spacing: 8
                    Text {
                        text: "❖"
                        color: Theme.primary
                        font.pixelSize: 14
                    }
                    Text {
                        text: "MAGSENSE STUDIO"
                        color: Theme.textOnSurface
                        font.family: Theme.fontSans
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        font.letterSpacing: 0.8
                    }

                    Rectangle { width: 1; height: 14; color: Theme.hairlineBorder; visible: win.width >= 1260 }

                    RowLayout {
                        visible: win.width >= 1260
                        spacing: 6
                        Text { text: "Megnito Rev 2"; color: Theme.textOnSurface; font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.DemiBold }
                        Text { text: "•"; color: Theme.outline; font.pixelSize: 10 }
                        Text { text: "5× MMC5983MA"; color: Theme.textOnSurfaceVariant; font.family: Theme.fontMono; font.pixelSize: 10 }
                        Text { text: "•"; color: Theme.outline; font.pixelSize: 10 }
                        Text { text: dashboardVM.sourceMode; color: Theme.textOnSurfaceVariant; font.family: Theme.fontMono; font.pixelSize: 10 }
                        Text { text: "•"; color: Theme.outline; font.pixelSize: 10 }
                        Rectangle { width: 6; height: 6; radius: 3; color: Theme.primary }
                        Text {
                            text: dashboardVM.streaming ? "Synced" : "Paused"
                            color: Theme.primaryFixed
                            font.family: Theme.fontMono
                            font.pixelSize: 10
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                // Center: Compact DAQ Control Pill
                Rectangle {
                    height: 28
                    width: daqPill.implicitWidth + 14
                    radius: Theme.radiusControl
                    color: Theme.surfaceContainer
                    border.width: 1
                    border.color: Theme.hairlineBorder

                    RowLayout {
                        id: daqPill
                        anchors.centerIn: parent
                        spacing: 8

                        // REC / LIVE Badge
                        Rectangle {
                            height: 20
                            width: recBadgeRow.implicitWidth + 12
                            radius: Theme.radiusSm
                            color: Theme.surfaceContainerLowest
                            border.width: 1
                            border.color: dashboardVM.recording ? Qt.rgba(Theme.error.r, Theme.error.g, Theme.error.b, 0.5) : Theme.hairlineBorder

                            RowLayout {
                                id: recBadgeRow
                                anchors.centerIn: parent
                                spacing: 5
                                Rectangle {
                                    width: 6
                                    height: 6
                                    radius: 3
                                    color: dashboardVM.recording ? Theme.error : (dashboardVM.streaming ? Theme.success : Theme.tertiary)
                                }
                                Text {
                                    text: (dashboardVM.recording ? "REC " : "DAQ ") + dashboardVM.recElapsedText
                                    color: Theme.textOnSurface
                                    font.family: Theme.fontMono
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: dashboardVM.toggleRecording()
                            }
                        }

                        Rectangle { width: 1; height: 14; color: Theme.hairlineBorder }

                        Text {
                            text: dashboardVM.sampleRateHz + " Hz  |  Buffer " + dashboardVM.bufferFillPct.toFixed(0) + "%"
                            color: Theme.textOnSurfaceVariant
                            font.family: Theme.fontMono
                            font.pixelSize: 11
                        }

                        Rectangle { width: 1; height: 14; color: Theme.hairlineBorder }

                        ActionButton {
                            label: dashboardVM.streaming ? "||" : ">"
                            buttonHeight: 20
                            fontSize: 10
                            onClicked: dashboardVM.toggleStreaming()
                        }

                        ActionButton {
                            label: "CSV"
                            buttonHeight: 20
                            fontSize: 10
                            onClicked: dashboardVM.exportFrameSnapshot()
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                // Right: Thermal Chip + Simulator/Hardware Drawer Trigger + Badge
                RowLayout {
                    spacing: 8

                    Rectangle {
                        height: 24
                        width: tempRow.implicitWidth + 14
                        radius: Theme.radiusControl
                        color: Theme.surfaceContainerLow
                        border.width: 1
                        border.color: Theme.hairlineBorder

                        RowLayout {
                            id: tempRow
                            anchors.centerIn: parent
                            spacing: 8
                            Text {
                                text: "Core Temp " + dashboardVM.boardTempC.toFixed(1) + "°C"
                                color: Theme.textOnSurfaceVariant
                                font.family: Theme.fontMono
                                font.pixelSize: 11
                            }
                            Text {
                                text: "MCU " + dashboardVM.mcuTempC.toFixed(1) + "°C"
                                color: Theme.outline
                                font.family: Theme.fontMono
                                font.pixelSize: 10
                            }
                        }
                    }

                    ActionButton {
                        label: "Rig / Sim"
                        active: simDrawer.visible
                        buttonHeight: 24
                        fontSize: 10
                        onClicked: simDrawer.visible = !simDrawer.visible
                    }

                    Rectangle {
                        width: 24
                        height: 24
                        radius: 12
                        color: Theme.primary
                        Text {
                            anchors.centerIn: parent
                            text: "MS"
                            color: Theme.textOnPrimary
                            font.family: Theme.fontSans
                            font.pixelSize: 10
                            font.weight: Font.Bold
                        }
                    }
                }
            }
        }

        // =====================================================================
        // 2. BODY: LEFT COMPACT ICON RAIL (56 px) + WORKSPACE STACK
        // =====================================================================
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Left Compact Icon Rail
            Rectangle {
                Layout.fillHeight: true
                Layout.preferredWidth: 56
                color: Theme.surfaceContainerLowest

                Rectangle {
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    width: 1
                    color: Theme.hairlineBorder
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.topMargin: 6
                    anchors.leftMargin: 5
                    anchors.rightMargin: 5
                    spacing: 4

                    Repeater {
                        model: navVM.pages
                        delegate: NavRailItem {
                            Layout.fillWidth: true
                            icon: modelData.icon
                            title: modelData.short
                            active: index === navVM.currentIndex
                            onClicked: navVM.setPage(index)
                        }
                    }

                    Item { Layout.fillHeight: true }
                }
            }

            // Central Workspace Container
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                StackLayout {
                    id: viewStack
                    anchors.fill: parent
                    currentIndex: navVM.currentIndex

                    MagneticImagingView {}    // 0 (Default landing)
                    Visualization3DView {}    // 1 (Phase 2)
                    LivePlotView {}           // 2 (Phase 2 - Chronos Scope)
                    AnalysisView {}           // 3 (Phase 3 restyle)
                    CalibrationView {}        // 4 (Phase 3 restyle)
                    RecordingView {}          // 5 (Phase 3 restyle)
                }

                // Floating Hardware / Simulator Drawer
                SimulatorDrawer {
                    id: simDrawer
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.topMargin: 8
                    anchors.rightMargin: 10
                }
            }
        }

        // =====================================================================
        // 3. BOTTOM GLOBAL STATUS BAR (24 px)
        // =====================================================================
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 24
            color: Theme.surfaceContainerLowest

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: Theme.hairlineBorder
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 10

                RowLayout {
                    spacing: 8
                    Rectangle { width: 6; height: 6; radius: 3; color: Theme.primary }
                    Text { text: "BUS: 3.31V"; color: Theme.textOnSurfaceVariant; font.family: Theme.fontMono; font.pixelSize: 10 }
                    Text { text: "|"; color: Theme.outline }
                    Text { text: "NODES: " + dashboardVM.activeCount + "/5 Locked"; color: Theme.textOnSurfaceVariant; font.family: Theme.fontMono; font.pixelSize: 10 }
                    Text { text: "|"; color: Theme.outline }
                    Text { text: "CORE CLK: 170.000 MHz"; color: Theme.textOnSurfaceVariant; font.family: Theme.fontMono; font.pixelSize: 10 }
                    Text { text: "|"; color: Theme.outline }
                    Text { text: "18-BIT Σ-Δ"; color: Theme.textOnSurfaceVariant; font.family: Theme.fontMono; font.pixelSize: 10 }
                }

                Item { Layout.fillWidth: true }

                RowLayout {
                    spacing: 8
                    Text {
                        visible: dashboardVM.snapshotNotice.length > 0
                        text: dashboardVM.snapshotNotice
                        color: Theme.success
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                    }
                    Text { text: "MODE: " + dashboardVM.sourceMode; color: Theme.textOnSurfaceVariant; font.family: Theme.fontMono; font.pixelSize: 10 }
                    Text { text: "|"; color: Theme.outline }
                    Text {
                        text: dashboardVM.streaming ? "STABLE" : "PAUSED"
                        color: dashboardVM.streaming ? Theme.primary : Theme.tertiary
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        font.weight: Font.Bold
                    }
                }
            }
        }
    }
}
