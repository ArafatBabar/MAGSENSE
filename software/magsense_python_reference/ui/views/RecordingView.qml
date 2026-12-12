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

            Rectangle { width: 7; height: 7; radius: 4; color: dashboardVM.recording ? Theme.errorText : Theme.primary }

            Text {
                text: "SESSION LOGS, USB HARDWARE & REPRODUCIBILITY"
                color: Theme.textOnSurface
                font.family: Theme.fontSans
                font.pixelSize: 12
                font.weight: Font.Bold
                font.letterSpacing: 0.6
            }

            Rectangle { width: 1; height: 14; color: Theme.hairlineBorder }

            Text {
                text: "ACTIVE: " + dashboardVM.sourceMode + "  •  COBS + CRC-16/CCITT (Rev 2: 82B)"
                color: Theme.primaryFixed
                font.family: Theme.fontMono
                font.pixelSize: 10
            }

            Item { Layout.fillWidth: true }

            Text {
                text: "CRC Err: " + dashboardVM.crcErrors + "  |  Dropped: " + dashboardVM.droppedFrames
                color: (dashboardVM.crcErrors > 0 || dashboardVM.droppedFrames > 0) ? Theme.tertiary : Theme.textOnSurfaceVariant
                font.family: Theme.fontMono
                font.pixelSize: 10
            }
        }
    }

    // =========================================================================
    // 2. Structured 2-Column Instrumentation Workbench
    // =========================================================================
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: "#07090d"

        RowLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 14

            // LEFT COLUMN: USB Hardware Link + Raw CSV Recorder
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 14

                // Card 1: Hardware Transport
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: hwCol.implicitHeight + 24
                    radius: Theme.radiusCard
                    color: Theme.surfaceContainerLow
                    border.width: 1
                    border.color: Theme.hairlineBorder

                    ColumnLayout {
                        id: hwCol
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "DATA SOURCE & STM32 USB CDC TRANSPORT"
                                color: Theme.textOnSurface
                                font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold
                                Layout.fillWidth: true
                            }
                            Text {
                                text: "MODE: " + dashboardVM.sourceMode
                                color: Theme.primary
                                font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.Bold
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            ActionButton {
                                label: "SIMULATED ARRAY"
                                active: dashboardVM.sourceMode === "SIM"
                                buttonHeight: 30
                                onClicked: dashboardVM.selectSource("SIM", "")
                            }

                            ActionButton {
                                label: "CONNECT USB CDC"
                                active: dashboardVM.sourceMode === "USB"
                                buttonHeight: 30
                                onClicked: {
                                    var txt = portCombo.currentText
                                    var dev = txt.split(" ")[0]
                                    dashboardVM.selectSource("USB", (dev.indexOf("COM") === 0 || dev.indexOf("/dev") === 0) ? dev : "")
                                }
                            }

                            StyledComboBox {
                                id: portCombo
                                model: dashboardVM.usbPorts
                                Layout.fillWidth: true
                            }

                            ActionButton {
                                label: "SCAN PORTS"
                                buttonHeight: 30
                                onClicked: dashboardVM.refresh_ports()
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 60
                            radius: Theme.radiusSm
                            color: Theme.surfaceContainerLowest
                            border.width: 1
                            border.color: Theme.hairlineBorder
                            ColumnLayout {
                                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10; anchors.topMargin: 5; anchors.bottomMargin: 5
                                spacing: 2
                                Text {
                                    text: "Wire: 0xA5 v2 (82B COBS+CRC16)  |  HW Flags: " + dashboardVM.hwFlagsSummary
                                    color: Theme.primaryFixed
                                    font.family: Theme.fontMono; font.pixelSize: 9; elide: Text.ElideRight; Layout.fillWidth: true
                                }
                                Text {
                                    text: "Inferred LED State (Host Mirror): " + dashboardVM.boardLedStateText
                                    color: Theme.secondary
                                    font.family: Theme.fontMono; font.pixelSize: 9; elide: Text.ElideRight; Layout.fillWidth: true
                                }
                                Text {
                                    text: "CRC:" + dashboardVM.crcErrors + "  COBS:" + dashboardVM.cobsErrors +
                                          "  Malformed:" + dashboardVM.malformedPackets + "  Drops:" + dashboardVM.droppedFrames +
                                          "  ACKs:" + dashboardVM.asciiAckCount + "  Reconn:" + dashboardVM.reconnectCount
                                    color: (dashboardVM.crcErrors + dashboardVM.cobsErrors + dashboardVM.malformedPackets + dashboardVM.droppedFrames) > 0 ? Theme.tertiary : Theme.textOnSurfaceVariant
                                    font.family: Theme.fontMono; font.pixelSize: 9; Layout.fillWidth: true
                                }
                            }
                        }
                    }
                }

                // Card 2: High-Speed Raw CSV + Metadata Sidecar Recorder
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Theme.radiusCard
                    color: Theme.surfaceContainerLow
                    border.width: 1
                    border.color: Theme.hairlineBorder

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "LOSSLESS RAW CSV + SHA-256 METADATA RECORDER"
                                color: Theme.textOnSurface
                                font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold
                                Layout.fillWidth: true
                            }
                            Rectangle {
                                height: 20; width: recStatTxt.implicitWidth + 12; radius: Theme.radiusSm
                                color: dashboardVM.recording ? "#2C1014" : Theme.surfaceContainerLowest
                                border.width: 1; border.color: dashboardVM.recording ? Theme.errorText : Theme.hairlineBorder
                                Text {
                                    id: recStatTxt
                                    anchors.centerIn: parent
                                    text: dashboardVM.recording ? ("REC (" + dashboardVM.recordingRows + " frames)") : "IDLE"
                                    color: dashboardVM.recording ? Theme.errorText : Theme.textOnSurfaceVariant
                                    font.family: Theme.fontMono; font.pixelSize: 9; font.weight: Font.Bold
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            ActionButton {
                                label: dashboardVM.recording ? "STOP CSV RECORDING" : "START CSV RECORDING"
                                primary: !dashboardVM.recording
                                buttonHeight: 32
                                onClicked: dashboardVM.toggleRecording()
                            }
                            Text {
                                text: "Always logs unmodified raw hardware readings; active zero-tare, rate & SHA-256 hash stored in .meta.json on stop."
                                color: Theme.outline
                                font.family: Theme.fontMono; font.pixelSize: 9
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 62
                            radius: Theme.radiusControl
                            color: Theme.surfaceContainerLowest
                            border.width: 1
                            border.color: Theme.hairlineBorder

                            ColumnLayout {
                                anchors.fill: parent; anchors.margins: 10; spacing: 4
                                Text { text: "ACTIVE / LAST RECORDING FILE"; color: Theme.outline; font.family: Theme.fontSans; font.pixelSize: 8; font.weight: Font.Bold }
                                Text {
                                    text: dashboardVM.recordingFile.length > 0 ? dashboardVM.recordingFile : "No session recorded yet (writes to magsense_app/recordings/)"
                                    color: Theme.primaryFixed
                                    font.family: Theme.fontMono; font.pixelSize: 10; elide: Text.ElideMiddle; Layout.fillWidth: true
                                }
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }
                }
            }

            // RIGHT COLUMN: Offline Session Replay & Integrity Inspector
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Theme.radiusCard
                color: Theme.surfaceContainerLow
                border.width: 1
                border.color: Theme.hairlineBorder

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "SESSION REPLAY & INTEGRITY INSPECTOR"
                            color: Theme.textOnSurface
                            font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold
                            Layout.fillWidth: true
                        }
                        ActionButton {
                            label: "REFRESH"
                            buttonHeight: 24; fontSize: 9
                            onClicked: dashboardVM.refresh_recordings()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        StyledComboBox {
                            id: replayCombo
                            model: dashboardVM.recordingFiles
                            Layout.fillWidth: true
                            onCurrentTextChanged: dashboardVM.inspectReplayFile(currentText)
                        }
                        ActionButton {
                            label: "PLAY SESSION"
                            primary: true
                            buttonHeight: 30
                            onClicked: dashboardVM.startReplay(replayCombo.currentText)
                        }
                    }

                    // Session Integrity & Metadata Grid
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: metaCol.implicitHeight + 16
                        radius: Theme.radiusControl
                        color: Theme.surfaceContainerLowest
                        border.width: 1
                        border.color: Theme.hairlineBorder

                        ColumnLayout {
                            id: metaCol
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: "RECORDED SESSION METADATA"
                                    color: Theme.outline; font.family: Theme.fontSans; font.pixelSize: 8; font.weight: Font.Bold
                                    Layout.fillWidth: true
                                }
                                Rectangle {
                                    height: 18; width: intBadge.implicitWidth + 10; radius: Theme.radiusSm
                                    property string st: dashboardVM.selectedReplayMeta.integrity_status || "MISSING"
                                    color: st === "SHA256_VERIFIED" ? "#0F291E" : Theme.surfaceContainerHigh
                                    border.width: 1
                                    border.color: st === "SHA256_VERIFIED" ? "#1B5E3F" : (st === "SHA256_MISMATCH" ? Theme.errorText : Theme.hairlineBorder)
                                    Text {
                                        id: intBadge
                                        anchors.centerIn: parent
                                        text: parent.st
                                        color: parent.st === "SHA256_VERIFIED" ? "#34D399" : (parent.st === "SHA256_MISMATCH" ? Theme.errorText : Theme.tertiary)
                                        font.family: Theme.fontMono; font.pixelSize: 8; font.weight: Font.Bold
                                    }
                                }
                            }

                            Repeater {
                                model: [
                                    { k: "Format:",         v: dashboardVM.selectedReplayMeta.format || "-" },
                                    { k: "Source / Rate:",  v: (dashboardVM.selectedReplayMeta.source_mode || "-") + " @ " + (dashboardVM.selectedReplayMeta.sample_rate_hz || 0) + " Hz" },
                                    { k: "Frames / Dur:",   v: (dashboardVM.selectedReplayMeta.row_count || 0) + " frames (" + ((dashboardVM.selectedReplayMeta.duration_s || 0).toFixed(2)) + " s)" },
                                    { k: "CSV Provenance:", v: dashboardVM.selectedReplayMeta.provenance || "-" },
                                    { k: "Zero-Tare Meta:", v: dashboardVM.selectedReplayMeta.was_zeroed ? "Tared snapshot captured in .meta.json" : "Unzeroed raw capture" },
                                    { k: "SHA-256 Digest:", v: dashboardVM.selectedReplayMeta.sha256_short || "-" }
                                ]
                                delegate: RowLayout {
                                    Layout.fillWidth: true
                                    Text { text: modelData.k; color: Theme.textOnSurfaceVariant; font.family: Theme.fontSans; font.pixelSize: 10; Layout.preferredWidth: 108 }
                                    Text { text: modelData.v; color: Theme.textOnSurface; font.family: Theme.fontMono; font.pixelSize: 10; elide: Text.ElideRight; Layout.fillWidth: true }
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 36
                        radius: Theme.radiusControl
                        color: Theme.surfaceContainerLowest
                        border.width: 1
                        border.color: Theme.hairlineBorder
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                            Text { text: "PLAYBACK:"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 9; font.weight: Font.Bold }
                            Text {
                                text: dashboardVM.replayProgressText
                                color: Theme.primary; font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.Bold
                                Layout.fillWidth: true
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }
                }
            }
        }
    }
}
