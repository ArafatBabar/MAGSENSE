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

    property var channelVisible: [true, true, true, true, true]
    property int spanPoints: 120
    property var chHistory: [[], [], [], [], []]

    function sensorAt(idx) {
        var rows = studioController.sensorRows
        if (rows && idx >= 0 && idx < rows.length) return rows[idx]
        return { index: idx, name: "S" + idx, xMm: 0, yMm: 0, bx: 0, by: 0, bz: 0, mag: 0, active: false }
    }

    function toggleCh(idx) {
        var arr = channelVisible.slice()
        arr[idx] = !arr[idx]
        channelVisible = arr
        if (scopeCanvas.visible) scopeCanvas.requestPaint()
    }

    function clearScope() {
        chHistory = [[], [], [], [], []]
        if (scopeCanvas.visible) scopeCanvas.requestPaint()
    }

    Connections {
        target: studioController
        function onUiRefreshTick() {
            if (!root.visible || !studioController.sourceActive) return
            var rows = studioController.sensorRows
            if (!rows || rows.length < 5) return
            var next = [[], [], [], [], []]
            for (var c = 0; c < 5; ++c) {
                var arr = root.chHistory[c] ? root.chHistory[c].slice() : []
                arr.push(rows[c].active ? Number(rows[c].mag) : 0.0)
                while (arr.length > root.spanPoints) arr.shift()
                next[c] = arr
            }
            root.chHistory = next
            if (scopeCanvas.visible) scopeCanvas.requestPaint()
        }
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
            Layout.fillWidth: true; Layout.preferredHeight: 38; color: Theme.bgPanel
            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }

            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 6

                Text { text: "CH"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                Repeater {
                    model: 5
                    delegate: ToolChip {
                        label: "S" + index
                        active: root.channelVisible[index]
                        buttonHeight: 24; fontSize: 12; horizPad: 8; minChipWidth: 36
                        onClicked: root.toggleCh(index)
                    }
                }

                Text { text: "|"; color: Theme.borderSubtle; font.family: Theme.fontMono; font.pixelSize: 12 }
                Text { text: "SPAN"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                Repeater {
                    model: [60, 120, 240]
                    delegate: ToolChip {
                        label: modelData + "pt"
                        active: root.spanPoints === modelData
                        buttonHeight: 24; fontSize: 12; horizPad: 8; minChipWidth: 44
                        onClicked: root.spanPoints = modelData
                    }
                }

                Item { Layout.fillWidth: true }

                ToolChip {
                    label: studioController.recording ? ("stop_csv:" + studioController.recordedRows) : "rec_csv"
                    active: studioController.recording
                    warningTone: studioController.recording
                    buttonHeight: 24; fontSize: 12
                    onClicked: studioController.toggleRecording()
                }
                ToolChip { label: "export_csv"; buttonHeight: 24; fontSize: 12; onClicked: studioController.exportTelemetryCsv() }
                ToolChip { label: "clear"; buttonHeight: 24; fontSize: 12; onClicked: root.clearScope() }
                ToolChip { label: "dock"; active: root.showDock; buttonHeight: 24; fontSize: 12; onClicked: root.showDock = !root.showDock }
            }
        }

        // Main Workspace + Right Dock
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 0

            // Left/Center: 5-Channel Oscilloscope + Live Telemetry Table
            ColumnLayout {
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 12; spacing: 12

                // 5-Channel Oscilloscope
                PanelCard {
                    highlighted: true
                    Layout.fillWidth: true; Layout.preferredHeight: 300
                    ColumnLayout {
                        anchors.fill: parent; spacing: 0

                        Rectangle {
                            Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 12
                                Text { text: "5-CHANNEL REAL-TIME OSCILLOSCOPE · |B| (uT)"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Repeater {
                                    model: studioController.sensorRows
                                    delegate: Text {
                                        text: "S" + modelData.index + ":" + (modelData.active ? Number(modelData.mag).toFixed(1) : "OFF")
                                        color: !modelData.active && studioController.sourceActive ? Theme.errorRed : (index === 0 ? Theme.textBright : Theme.textSecondary)
                                        font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold
                                    }
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 6
                            color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                            Canvas {
                                id: scopeCanvas
                                anchors.fill: parent
                                onPaint: {
                                    if (width <= 0 || height <= 0) return
                                    var ctx = getContext("2d")
                                    ctx.fillStyle = "#0A0A0B"
                                    ctx.fillRect(0, 0, width, height)
                                    ctx.strokeStyle = "#1A1C1F"
                                    ctx.lineWidth = 1
                                    for (var x = width / 10; x < width; x += width / 10) {
                                        ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, height); ctx.stroke()
                                    }
                                    for (var y = height / 6; y < height; y += height / 6) {
                                        ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(width, y); ctx.stroke()
                                    }
                                    var maxV = 40.0
                                    for (var c = 0; c < 5; ++c) {
                                        if (!root.channelVisible[c]) continue
                                        var arr = root.chHistory[c]
                                        if (!arr) continue
                                        for (var i = 0; i < arr.length; ++i) {
                                            if (arr[i] > maxV) maxV = arr[i]
                                        }
                                    }
                                    maxV *= 1.15
                                    var cols = ["#FFFFFF", "#D1D5DB", "#9CA3AF", "#6B727D", "#4B5563"]
                                    for (var ch = 4; ch >= 0; --ch) {
                                        if (!root.channelVisible[ch]) continue
                                        var pts = root.chHistory[ch]
                                        if (!pts || pts.length < 2) continue
                                        ctx.strokeStyle = cols[ch]
                                        ctx.lineWidth = ch === 0 ? 2.2 : 1.3
                                        ctx.beginPath()
                                        for (var k = 0; k < pts.length; ++k) {
                                            var px = (k / Math.max(1, root.spanPoints - 1)) * width
                                            var py = height - 10 - (pts[k] / maxV) * (height - 20)
                                            if (k === 0) ctx.moveTo(px, py); else ctx.lineTo(px, py)
                                        }
                                        ctx.stroke()
                                    }
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true; Layout.preferredHeight: 24; color: Theme.bgPanel
                            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: Theme.borderSubtle }
                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                Text { text: "RATE: " + studioController.actualRateHz.toFixed(1) + " / " + studioController.requestedRateHz + " Hz · SEQ: " + studioController.latestSeq; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                Item { Layout.fillWidth: true }
                                Text { text: "RING: " + studioController.bufferCount + " / " + studioController.bufferCapacity + " · DROP: " + studioController.droppedPackets; color: studioController.droppedPackets > 0 ? Theme.errorRed : Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }
                        }
                    }
                }

                // Live Telemetry Channel Matrix Table + CSV Path
                PanelCard {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    ColumnLayout {
                        anchors.fill: parent; spacing: 0
                        Rectangle {
                            Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                Text { text: "LIVE TELEMETRY STREAM MATRIX"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text {
                                    visible: studioController.recordingFile.length > 0
                                    text: (studioController.recording ? "REC: " : "CSV: ") + studioController.recordingFile
                                    color: studioController.recording ? Theme.warnAmber : Theme.textSecondary
                                    font.family: Theme.fontMono; font.pixelSize: 11; elide: Text.ElideMiddle; Layout.maximumWidth: 380
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 8; spacing: 4

                            RowLayout {
                                Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8; spacing: 8
                                Text { Layout.preferredWidth: 110; text: "CHANNEL"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                                Text { Layout.preferredWidth: 84; text: "POS (mm)"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                                Text { Layout.fillWidth: true; text: "Bx (uT)"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                                Text { Layout.fillWidth: true; text: "By (uT)"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                                Text { Layout.fillWidth: true; text: "Bz (uT)"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                                Text { Layout.fillWidth: true; text: "|B| TOTAL"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                                Text { Layout.preferredWidth: 74; horizontalAlignment: Text.AlignRight; text: "STATUS"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                            }

                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                            Repeater {
                                model: studioController.sensorRows
                                delegate: Rectangle {
                                    Layout.fillWidth: true; Layout.fillHeight: true
                                    color: index % 2 === 0 ? Theme.bgPanelElevated : Theme.bgPanel
                                    border.width: 1; border.color: !modelData.active && studioController.sourceActive ? Theme.errorRed : Theme.borderSubtle
                                    RowLayout {
                                        anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 8
                                        Text { Layout.preferredWidth: 110; text: "S" + modelData.index + " " + modelData.name; color: modelData.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                        Text { Layout.preferredWidth: 84; text: "(" + Number(modelData.xMm).toFixed(0) + ", " + Number(modelData.yMm).toFixed(0) + ")"; color: Theme.textMuted; font.family: Theme.fontMono; font.pixelSize: 11 }
                                        Text { Layout.fillWidth: true; text: (modelData.bx >= 0 ? "+" : "") + Number(modelData.bx).toFixed(2); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 12 }
                                        Text { Layout.fillWidth: true; text: (modelData.by >= 0 ? "+" : "") + Number(modelData.by).toFixed(2); color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12 }
                                        Text { Layout.fillWidth: true; text: (modelData.bz >= 0 ? "+" : "") + Number(modelData.bz).toFixed(2); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 12 }
                                        Text { Layout.fillWidth: true; text: modelData.active ? (Number(modelData.mag).toFixed(2) + " uT") : "OFFLINE"; color: modelData.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold }
                                        Text {
                                            Layout.preferredWidth: 74; horizontalAlignment: Text.AlignRight
                                            text: modelData.active ? (studioController.hardwareActive ? "OK:HW" : "OK:SIM") : "OFFLINE"
                                            color: modelData.active ? Theme.textBright : Theme.errorRed
                                            font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold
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
                Layout.preferredWidth: 360; Layout.fillHeight: true; color: Theme.bgPanel
                Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: Theme.borderSubtle }

                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 12; spacing: 10

                    // 1. Acquisition & Control
                    PanelCard {
                        cornerRadius: Theme.radiusControl; color: Theme.bgPanelElevated
                        Layout.fillWidth: true; Layout.preferredHeight: 132
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 8; spacing: 6
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "ACQUISITION & STREAM"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text {
                                    text: studioController.streaming ? "RUN" : (studioController.paused ? "PAUSED" : "IDLE")
                                    color: studioController.streaming ? Theme.textBright : (studioController.paused ? Theme.warnAmber : Theme.textSecondary)
                                    font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold
                                }
                            }
                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                Rectangle {
                                    Layout.fillWidth: true; Layout.preferredHeight: 44; color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; Text { text: "SOURCE"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: studioController.hardwareActive ? studioController.selectedPort : (studioController.simulationActive ? "SIM" : "NONE"); color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold } }
                                }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.preferredHeight: 44; color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; Text { text: "SAMPLE RATE"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: studioController.actualRateHz.toFixed(1) + " Hz"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold } }
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; active: studioController.streaming; label: studioController.streaming ? "[pause]" : "[start]"; onClicked: studioController.streaming ? studioController.pauseAcquisition() : studioController.startAcquisition() }
                                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; label: "[stop]"; onClicked: studioController.stopAcquisition() }
                                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; active: studioController.isZeroed; label: studioController.isZeroed ? "[clr0]" : "[zero]"; onClicked: studioController.isZeroed ? studioController.clearBaseline() : studioController.zeroBaseline() }
                            }
                        }
                    }

                    // 2. Stream Stats & Recorder
                    PanelCard {
                        cornerRadius: Theme.radiusControl; color: Theme.bgPanelElevated
                        Layout.fillWidth: true; Layout.fillHeight: true
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 8; spacing: 8
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "STREAM STATS & RECORDER"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text { text: studioController.recording ? "REC" : "IDLE"; color: studioController.recording ? Theme.warnAmber : Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                            }
                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                            GridLayout {
                                Layout.fillWidth: true; Layout.fillHeight: true; columns: 2; columnSpacing: 6; rowSpacing: 6
                                Rectangle {
                                    Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; Text { text: "FRAMES"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: studioController.totalPackets.toString(); color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 16; font.weight: Font.Bold } }
                                }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; Text { text: "DROPPED"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: studioController.droppedPackets.toString(); color: studioController.droppedPackets > 0 ? Theme.errorRed : Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 16; font.weight: Font.Bold } }
                                }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; Text { text: "NOISE RMS"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: studioController.noiseRmsUt.toFixed(2) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 16; font.weight: Font.Bold } }
                                }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; Text { text: "PEAK HOLD"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: studioController.peakHoldUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 16; font.weight: Font.Bold } }
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                ToolChip { Layout.fillWidth: true; buttonHeight: 28; fontSize: 11; active: studioController.recording; warningTone: studioController.recording; label: studioController.recording ? "[stop_csv:" + studioController.recordedRows + "]" : "[rec_csv]"; onClicked: studioController.toggleRecording() }
                                ToolChip { Layout.fillWidth: true; buttonHeight: 28; fontSize: 11; label: "[export_csv]"; onClicked: studioController.exportTelemetryCsv() }
                            }
                        }
                    }

                    // 3. Sim Controls
                    PanelCard {
                        cornerRadius: Theme.radiusControl; color: Theme.bgPanelElevated
                        Layout.fillWidth: true; Layout.preferredHeight: 92
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 8; spacing: 5
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "SIM CONTROLS"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text { text: "Z: " + studioController.simDipoleZMm.toFixed(1) + " mm"; color: Theme.warnAmber; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }
                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; label: "[z -2mm]"; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.max(12, studioController.simDipoleZMm - 2)) }
                                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; label: "[z +2mm]"; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.min(50, studioController.simDipoleZMm + 2)) }
                                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; label: "[reset]"; onClicked: studioController.resetSimulation() }
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // 2. MOBILE LANDSCAPE LAYOUT (880x400 target)
    // =========================================================================
    RowLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 8
        visible: root.isMobileLandscape && !root.isNarrowPortrait

        // Left 8 cols: Live 5-Channel Stream Matrix + Controls
        PanelCard {
            highlighted: true
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 8
            ColumnLayout {
                anchors.fill: parent; spacing: 0
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: 24; color: Theme.bgPanel
                    Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                        Text { text: "TELEMETRY PACKET STREAM · " + studioController.actualRateHz.toFixed(1) + " Hz"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                        Item { Layout.fillWidth: true }
                        Text { text: "SEQ " + studioController.latestSeq; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 6; spacing: 4
                    Repeater {
                        model: studioController.sensorRows
                        delegate: Rectangle {
                            Layout.fillWidth: true; Layout.fillHeight: true
                            color: index % 2 === 0 ? Theme.bgPanelElevated : Theme.bgPanel
                            border.width: 1; border.color: !modelData.active && studioController.sourceActive ? Theme.errorRed : Theme.borderSubtle
                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 8
                                Text { Layout.preferredWidth: 68; text: "S" + modelData.index + " " + modelData.name; color: modelData.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                                Text { Layout.fillWidth: true; text: modelData.active ? ("(" + Number(modelData.bx).toFixed(1) + ", " + Number(modelData.by).toFixed(1) + ", " + Number(modelData.bz).toFixed(1) + ")") : "OFFLINE"; color: modelData.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontMono; font.pixelSize: 11 }
                                Text { text: modelData.active ? (Number(modelData.mag).toFixed(1) + " uT") : "OFF"; color: modelData.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 14; font.weight: Font.Bold }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: 34; color: Theme.bgPanel
                    Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: Theme.borderSubtle }
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6; spacing: 4
                        ToolChip { buttonHeight: 24; fontSize: 10; horizPad: 5; active: studioController.streaming; label: studioController.streaming ? "[pause]" : "[start]"; onClicked: studioController.streaming ? studioController.pauseAcquisition() : studioController.startAcquisition() }
                        ToolChip { buttonHeight: 24; fontSize: 10; horizPad: 5; label: "[stop]"; onClicked: studioController.stopAcquisition() }
                        ToolChip { buttonHeight: 24; fontSize: 10; horizPad: 5; active: studioController.isZeroed; label: "[zero]"; onClicked: studioController.isZeroed ? studioController.clearBaseline() : studioController.zeroBaseline() }
                        ToolChip { buttonHeight: 24; fontSize: 10; horizPad: 5; active: studioController.recording; warningTone: studioController.recording; label: studioController.recording ? ("[stop:" + studioController.recordedRows + "]") : "[rec]"; onClicked: studioController.toggleRecording() }
                        Item { Layout.fillWidth: true }
                        Text { text: "PKT:" + studioController.totalPackets + " DROP:" + studioController.droppedPackets; color: studioController.droppedPackets > 0 ? Theme.errorRed : Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                    }
                }
            }
        }

        // Right 4 cols: Channel Stats
        PanelCard {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 4
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 8; spacing: 6
                Text { text: "CHANNEL STATS"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                ColumnLayout {
                    Layout.fillWidth: true; Layout.fillHeight: true; spacing: 4
                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                        RowLayout { anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; Text { text: "PEAK |B|"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 } Item { Layout.fillWidth: true } Text { text: studioController.peakMagUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold } }
                    }
                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                        RowLayout { anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; Text { text: "PEAK HOLD"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 } Item { Layout.fillWidth: true } Text { text: studioController.peakHoldUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold } }
                    }
                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                        RowLayout { anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; Text { text: "NOISE RMS"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 } Item { Layout.fillWidth: true } Text { text: studioController.noiseRmsUt.toFixed(2) + " uT"; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 12 } }
                    }
                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                        RowLayout { anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; Text { text: "LINK QUAL"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 } Item { Layout.fillWidth: true } Text { text: studioController.linkQualityPct.toFixed(1) + "%"; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 12 } }
                    }
                }
                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; label: "[export csv]"; onClicked: studioController.exportTelemetryCsv() }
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
            width: parent.width; spacing: 8

            Flow {
                Layout.fillWidth: true; Layout.margins: 8; spacing: 6
                ToolChip { label: studioController.streaming ? "[pause]" : "[start]"; active: studioController.streaming; onClicked: studioController.streaming ? studioController.pauseAcquisition() : studioController.startAcquisition() }
                ToolChip { label: "[stop]"; onClicked: studioController.stopAcquisition() }
                ToolChip { label: studioController.recording ? ("[stop:" + studioController.recordedRows + "]") : "[rec_csv]"; active: studioController.recording; warningTone: studioController.recording; onClicked: studioController.toggleRecording() }
                ToolChip { label: "[export]"; onClicked: studioController.exportTelemetryCsv() }
            }

            PanelCard {
                Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8
                Layout.preferredHeight: portTblCol.implicitHeight + 16
                ColumnLayout {
                    id: portTblCol
                    anchors.fill: parent; anchors.margins: 8; spacing: 4
                    Text { text: "5-SENSOR LIVE STREAM (" + studioController.actualRateHz.toFixed(1) + " Hz)"; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                    Repeater {
                        model: studioController.sensorRows
                        delegate: Rectangle {
                            Layout.fillWidth: true; height: 42; color: Theme.bgPanelElevated; border.width: 1; border.color: modelData.active ? Theme.borderSubtle : Theme.errorRed
                            Column {
                                anchors.fill: parent; anchors.margins: 6; spacing: 1
                                RowLayout {
                                    width: parent.width
                                    Text { text: "S" + modelData.index + " " + modelData.name; color: modelData.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: modelData.active ? (Number(modelData.mag).toFixed(2) + " uT") : "OFFLINE"; color: modelData.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 14; font.weight: Font.Bold }
                                }
                                Text { text: modelData.active ? ("Bx:" + Number(modelData.bx).toFixed(1) + " By:" + Number(modelData.by).toFixed(1) + " Bz:" + Number(modelData.bz).toFixed(1)) : "OFFLINE"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                            }
                        }
                    }
                }
            }

            Item { Layout.preferredHeight: 8 }
        }
    }
}
