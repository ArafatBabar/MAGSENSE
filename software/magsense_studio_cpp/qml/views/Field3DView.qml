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

    property string quantityMode: "mag"
    property string colormapName: "Turbo"
    property bool showPointCloud: true
    property bool showVectors: false
    property bool showSensors: true
    property bool showDipoleModel: true
    property double volumeSpanMm: 60.0
    property int gridNx: 16
    property int gridNz: 10
    property bool logScale: false
    property bool showTrail: true

    function setVolumePreset(spanMm) {
        volumeSpanMm = spanMm
        if (spanMm > 70.0 && !logScale) {
            logScale = true
        }
    }

    function cycleDensity() {
        if (gridNx === 13) { gridNx = 16; gridNz = 10 }
        else if (gridNx === 16) { gridNx = 20; gridNz = 12 }
        else { gridNx = 13; gridNz = 8 }
    }

    function sensorAt(idx) {
        var rows = studioController.sensorRows
        if (rows && idx >= 0 && idx < rows.length) return rows[idx]
        return { index: idx, name: "S" + idx, xMm: 0, yMm: 0, bx: 0, by: 0, bz: 0, mag: 0, active: false }
    }

    function cycleColormap() {
        if (colormapName === "Turbo") colormapName = "Inferno"
        else if (colormapName === "Inferno") colormapName = "Viridis"
        else colormapName = "Turbo"
    }

    function activeF3d() {
        if (isNarrowPortrait) return portF3d
        if (isMobileLandscape) return mobF3d
        return deskF3d
    }

    Connections {
        target: studioController
        function onUiRefreshTick() {
            if (root.visible && !root.isMobileLandscape && !root.isNarrowPortrait && zDecayCanvas.visible) {
                zDecayCanvas.requestPaint()
            }
        }
    }

    // =========================================================================
    // 1. DESKTOP LAYOUT (>= 960x520)
    // =========================================================================
    ColumnLayout {
        anchors.fill: parent
        visible: !root.isMobileLandscape && !root.isNarrowPortrait
        spacing: 0

        // Compact Dual-Row Action Strip (fits 1280px+ cleanly)
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 68; color: Theme.bgPanel
            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 12; anchors.rightMargin: 12; anchors.topMargin: 5; anchors.bottomMargin: 5
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true; spacing: 6
                    Text { text: "CAM"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                    ToolChip { label: "iso";   buttonHeight: 24; fontSize: 12; horizPad: 8; minChipWidth: 38; onClicked: deskF3d.setViewPreset("iso") }
                    ToolChip { label: "top";   buttonHeight: 24; fontSize: 12; horizPad: 8; minChipWidth: 38; onClicked: deskF3d.setViewPreset("top") }
                    ToolChip { label: "front"; buttonHeight: 24; fontSize: 12; horizPad: 8; minChipWidth: 44; onClicked: deskF3d.setViewPreset("front") }
                    ToolChip { label: "side";  buttonHeight: 24; fontSize: 12; horizPad: 8; minChipWidth: 40; onClicked: deskF3d.setViewPreset("side") }
                    ToolChip { label: "reset"; buttonHeight: 24; fontSize: 12; horizPad: 8; minChipWidth: 44; onClicked: deskF3d.resetCamera() }

                    Text { text: "|"; color: Theme.borderSubtle; font.family: Theme.fontMono; font.pixelSize: 12 }
                    Text { text: "CH"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }

                    Repeater {
                        model: [{ id: "mag", lbl: "|B|" }, { id: "bx", lbl: "Bx" }, { id: "by", lbl: "By" }, { id: "bz", lbl: "Bz" }]
                        delegate: ToolChip {
                            label: modelData.lbl; active: root.quantityMode === modelData.id
                            buttonHeight: 24; fontSize: 12; horizPad: 8; minChipWidth: 34
                            onClicked: root.quantityMode = modelData.id
                        }
                    }

                    Text { text: "|"; color: Theme.borderSubtle; font.family: Theme.fontMono; font.pixelSize: 12 }
                    Text { text: "LAYER"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                    ToolChip { label: "points";  active: root.showPointCloud;  buttonHeight: 24; fontSize: 12; onClicked: root.showPointCloud = !root.showPointCloud }
                    ToolChip { label: "vectors"; active: root.showVectors;     buttonHeight: 24; fontSize: 12; onClicked: root.showVectors = !root.showVectors }
                    ToolChip { label: "sensors"; active: root.showSensors;     buttonHeight: 24; fontSize: 12; onClicked: root.showSensors = !root.showSensors }
                    ToolChip { label: "dipole";  active: root.showDipoleModel; buttonHeight: 24; fontSize: 12; onClicked: root.showDipoleModel = !root.showDipoleModel }
                    ToolChip { label: "trail";   active: root.showTrail;       buttonHeight: 24; fontSize: 12; onClicked: root.showTrail = !root.showTrail }

                    Item { Layout.fillWidth: true }

                    ToolChip { label: "lut:" + root.colormapName; buttonHeight: 24; fontSize: 12; onClicked: root.cycleColormap() }
                    ToolChip { label: "dock"; active: root.showDock; buttonHeight: 24; fontSize: 12; onClicked: root.showDock = !root.showDock }
                }

                RowLayout {
                    Layout.fillWidth: true; spacing: 6
                    Text { text: "VOL"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                    Repeater {
                        model: [
                            { span: 60,  lbl: "60mm" },
                            { span: 160, lbl: "160mm" },
                            { span: 300, lbl: "300mm" }
                        ]
                        delegate: ToolChip {
                            label: modelData.lbl
                            active: Math.abs(root.volumeSpanMm - modelData.span) < 5.0
                            buttonHeight: 22; fontSize: 11; horizPad: 7; minChipWidth: 46
                            onClicked: root.setVolumePreset(modelData.span)
                        }
                    }
                    Text { text: "|"; color: Theme.borderSubtle; font.family: Theme.fontMono; font.pixelSize: 11 }
                    ToolChip {
                        label: "pts:" + (root.gridNx * root.gridNx * root.gridNz)
                        active: root.gridNx >= 16
                        buttonHeight: 22; fontSize: 11
                        onClicked: root.cycleDensity()
                    }
                    ToolChip { label: "log"; active: root.logScale; buttonHeight: 22; fontSize: 11; onClicked: root.logScale = !root.logScale }
                    ToolChip { label: "avg:" + studioController.oversampleCount + "x"; active: studioController.oversampleCount > 1; buttonHeight: 22; fontSize: 11; onClicked: studioController.cycleOversample() }
                    ToolChip {
                        label: studioController.sensorsEqualized ? "eq:ON" : "eq_arr"
                        active: studioController.sensorsEqualized
                        buttonHeight: 22; fontSize: 11
                        onClicked: studioController.sensorsEqualized ? studioController.clearEqualizeSensors() : studioController.equalizeSensors()
                    }
                    ToolChip { label: "clr_trail"; buttonHeight: 22; fontSize: 11; onClicked: deskF3d.clearTrail() }

                    Item { Layout.fillWidth: true }

                    Text {
                        text: deskF3d.fitValid
                              ? ("V=" + deskF3d.speedMmPerS.toFixed(0) + "mm/s  ±σ(" + deskF3d.sigmaXMm.toFixed(1) + "," + deskF3d.sigmaYMm.toFixed(1) + "," + deskF3d.sigmaZMm.toFixed(1) + ")mm")
                              : "Kalman Tracker Idle"
                        color: deskF3d.fitValid ? Theme.textPrimary : Theme.textMuted
                        font.family: Theme.fontMono; font.pixelSize: 11
                    }
                }
            }
        }

        // Main Workspace + Right Dock
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 0

            // Left/Center 3D Viewport + Bottom Inversion Row
            ColumnLayout {
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 12; spacing: 12

                // 3D Volumetric Dipole Viewport
                PanelCard {
                    highlighted: true
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 280
                    Layout.preferredHeight: 520

                    ColumnLayout {
                        anchors.fill: parent; spacing: 0

                        Rectangle {
                            Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 10
                                Text { text: "3D VOLUMETRIC DIPOLE & POINT CLOUD · " + root.quantityMode.toUpperCase() + "(x,y,z)"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text { text: "AZ " + deskF3d.azimuthDeg.toFixed(0) + "° · EL " + (deskF3d.elevationDeg >= 0 ? "+" : "") + deskF3d.elevationDeg.toFixed(0) + "°"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                Text { text: "VOXELS: " + deskF3d.pointCount; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 6; spacing: 6

                            Rectangle {
                                Layout.fillWidth: true; Layout.fillHeight: true
                                color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                                Field3DItem {
                                    id: deskF3d
                                    anchors.fill: parent
                                    controller: studioController
                                    quantityMode: root.quantityMode
                                    colormapName: root.colormapName
                                    showPointCloud: root.showPointCloud
                                    showVectors: root.showVectors
                                    showSensors: root.showSensors
                                    showDipoleModel: root.showDipoleModel
                                    volumeSpanMm: root.volumeSpanMm
                                    gridNx: root.gridNx
                                    gridNz: root.gridNz
                                    logScale: root.logScale
                                    showTrail: root.showTrail
                                }
                                PinchHandler {
                                    target: null
                                    grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.CanTakeOverFromHandlersOfSameType
                                    property real startDist: 150.0
                                    onActiveChanged: if (active) startDist = deskF3d.distanceMm
                                    onActiveScaleChanged: if (active) deskF3d.setDistanceMm(startDist / Math.max(0.25, activeScale))
                                }
                            }

                            // 3D Colorbar
                            ColumnLayout {
                                Layout.fillHeight: true; Layout.preferredWidth: 38; spacing: 3
                                Text { Layout.alignment: Qt.AlignHCenter; text: Math.max(studioController.peakMagUt, deskF3d.volumePeakUt).toFixed(0); color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 12; font.weight: Font.Bold }
                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter; Layout.fillHeight: true; width: 14
                                    border.width: 1; border.color: Theme.borderSubtle
                                    gradient: Gradient {
                                        GradientStop { position: 0.00; color: root.colormapName === "Inferno" ? "#FCF4A8" : (root.colormapName === "Viridis" ? "#FDE725" : "#E8382A") }
                                        GradientStop { position: 0.35; color: root.colormapName === "Inferno" ? "#EE802A" : (root.colormapName === "Viridis" ? "#21918C" : "#F5C034") }
                                        GradientStop { position: 0.70; color: root.colormapName === "Inferno" ? "#A02E5C" : (root.colormapName === "Viridis" ? "#3B528B" : "#30BAE0") }
                                        GradientStop { position: 1.00; color: root.colormapName === "Inferno" ? "#240E58" : (root.colormapName === "Viridis" ? "#440154" : "#3A5CD2") }
                                    }
                                }
                                Text { Layout.alignment: Qt.AlignHCenter; text: (studioController.peakMagUt * 0.5).toFixed(0); color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                                Text { Layout.alignment: Qt.AlignHCenter; text: "0 uT"; color: Theme.textMuted; font.family: Theme.fontMono; font.pixelSize: 10 }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true; Layout.preferredHeight: 24; color: Theme.bgPanel
                            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: Theme.borderSubtle }
                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                Text { text: "GRID: " + root.gridNx + "×" + root.gridNx + "×" + root.gridNz + " (" + root.volumeSpanMm.toFixed(0) + "×" + root.volumeSpanMm.toFixed(0) + "×" + deskF3d.zMaxMm.toFixed(0) + " mm)" + (root.logScale ? " · LOG" : ""); color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                Item { Layout.fillWidth: true }
                                Text {
                                    text: deskF3d.fitValid
                                          ? ("TRACK: (" + deskF3d.dipoleXMm.toFixed(1) + ", " + deskF3d.dipoleYMm.toFixed(1) + ", " + deskF3d.dipoleZMm.toFixed(1) + ") mm")
                                          : "TRACK: AMBIENT / WEAK (<1.2 uT)"
                                    color: deskF3d.fitValid ? Theme.warnAmber : Theme.textSecondary
                                    font.family: Theme.fontMono; font.pixelSize: 11
                                }
                            }
                        }
                    }
                }

                // Bottom Row: Dipole Inversion Fit (5 cols) + Z-Axis Decay Profile (7 cols)
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: 164
                    Layout.minimumHeight: 156
                    Layout.maximumHeight: 172
                    spacing: 12

                    PanelCard {
                        Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 5
                        ColumnLayout {
                            anchors.fill: parent; spacing: 0
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 26; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                                    Text { text: "DIPOLE INVERSION FIT"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "R² = " + deskF3d.dipoleR2.toFixed(3); color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 14; font.weight: Font.Bold }
                                }
                            }
                            GridLayout {
                                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 8
                                columns: 2; columnSpacing: 6; rowSpacing: 6

                                Rectangle {
                                    Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; width: parent.width - 12; Text { text: "CONFIDENCE"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: deskF3d.dipoleConfPct.toFixed(0) + "%"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 16; font.weight: Font.Bold } }
                                }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; width: parent.width - 12; Text { text: "EST. DEPTH Z"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: deskF3d.fitValid ? (deskF3d.dipoleZMm.toFixed(1) + " mm") : "---"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 16; font.weight: Font.Bold } }
                                }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; width: parent.width - 12; Text { text: "CENTER |B|"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: studioController.centerMagUt.toFixed(1) + " uT"; color: Theme.textPrimary; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold } }
                                }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; width: parent.width - 12; Text { text: "SOLVER STATUS"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: deskF3d.fitValid ? "LOCKED" : "AMBIENT"; color: deskF3d.fitValid ? Theme.warnAmber : Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 13; font.weight: Font.Bold } }
                                }
                            }
                        }
                    }

                    PanelCard {
                        Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 7
                        ColumnLayout {
                            anchors.fill: parent; spacing: 0
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 26; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                                    Text { text: "Z-AXIS DECAY PROFILE (0.." + Math.max(60, Math.round(deskF3d.zMaxMm * 1.1)).toFixed(0) + " mm)"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: deskF3d.fitValid ? ("FIT Z=" + deskF3d.dipoleZMm.toFixed(1) + " mm") : "NO DIPOLE"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold }
                                }
                            }
                            Rectangle {
                                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 6
                                color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                                Canvas {
                                    id: zDecayCanvas
                                    anchors.fill: parent
                                    onPaint: {
                                        if (width <= 0 || height <= 0) return
                                        var ctx = getContext("2d")
                                        ctx.fillStyle = "#0A0A0B"
                                        ctx.fillRect(0, 0, width, height)
                                        ctx.strokeStyle = "#1A1C1F"
                                        ctx.lineWidth = 1
                                        for (var y = 22; y < height; y += 22) { ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(width, y); ctx.stroke() }
                                        for (var x = width / 6; x < width; x += width / 6) { ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, height); ctx.stroke() }

                                        var zPlotMax = Math.max(60.0, deskF3d.zMaxMm * 1.1)
                                        var zPeak = deskF3d.fitValid ? Math.max(4.0, Math.min(zPlotMax - 5.0, deskF3d.dipoleZMm)) : 18.0
                                        var amp = Math.max(10.0, studioController.peakMagUt)
                                        ctx.strokeStyle = "#F98E09"
                                        ctx.lineWidth = 2
                                        ctx.beginPath()
                                        for (var px = 0; px <= width; px += 4) {
                                            var z = (px / width) * zPlotMax
                                            var dz = (z - zPeak) / Math.max(9.0, zPeak * 0.65)
                                            var val = amp / Math.pow(1.0 + dz * dz, 1.5)
                                            var py = height - 10 - (val / (amp * 1.15)) * (height - 20)
                                            if (px === 0) ctx.moveTo(px, py); else ctx.lineTo(px, py)
                                        }
                                        ctx.stroke()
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
                    anchors.fill: parent; anchors.margins: 12; spacing: 10

                    // 1. 3D CAMERA & ZOOM
                    PanelCard {
                        cornerRadius: Theme.radiusControl; color: Theme.bgPanelElevated
                        Layout.fillWidth: true; Layout.preferredHeight: 132
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 8; spacing: 6
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "3D CAMERA & ZOOM"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text { text: "LMB Orbit · RMB Pan"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }
                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                Rectangle {
                                    Layout.fillWidth: true; Layout.preferredHeight: 44; color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; Text { text: "AZ"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: deskF3d.azimuthDeg.toFixed(0) + "°"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 16; font.weight: Font.Bold } }
                                }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.preferredHeight: 44; color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; Text { text: "EL"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: (deskF3d.elevationDeg >= 0 ? "+" : "") + deskF3d.elevationDeg.toFixed(0) + "°"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 16; font.weight: Font.Bold } }
                                }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.preferredHeight: 44; color: Theme.bgPanel; border.width: 1; border.color: Theme.borderSubtle
                                    Column { anchors.centerIn: parent; Text { text: "DIST"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Text { text: deskF3d.distanceMm.toFixed(0) + "mm"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 16; font.weight: Font.Bold } }
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; label: "[zoom +]"; onClicked: deskF3d.zoomBy(-Math.max(20, deskF3d.distanceMm * 0.16)) }
                                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; label: "[zoom -]"; onClicked: deskF3d.zoomBy(Math.max(20, deskF3d.distanceMm * 0.16)) }
                                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; active: true; label: "[reset]"; onClicked: deskF3d.resetCamera() }
                            }
                        }
                    }

                    // 2. 5-SENSOR 3D VECTORS
                    PanelCard {
                        cornerRadius: Theme.radiusControl; color: Theme.bgPanelElevated
                        Layout.fillWidth: true; Layout.fillHeight: true
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 8; spacing: 6
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "5-SENSOR 3D VECTORS"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text { text: "Bx / By / Bz (uT)"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }
                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                            Item { Layout.fillHeight: true }
                            ColumnLayout {
                                Layout.fillWidth: true; Layout.fillHeight: false; spacing: 5
                                Repeater {
                                    model: studioController.sensorRows
                                    delegate: Rectangle {
                                        Layout.fillWidth: true; Layout.fillHeight: false; Layout.preferredHeight: 34
                                        color: index === 0 ? Theme.bgControl : Theme.bgPanel
                                        border.width: 1; border.color: !modelData.active && studioController.sourceActive ? Theme.errorRed : (index === 0 ? Theme.borderActive : Theme.borderSubtle)
                                        RowLayout {
                                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 6
                                            Text { text: "S" + modelData.index; color: (!modelData.active && studioController.sourceActive) ? Theme.errorRed : Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                            Text {
                                                Layout.fillWidth: true
                                                text: modelData.active ? (Number(modelData.bx).toFixed(1) + " / " + Number(modelData.by).toFixed(1) + " / " + Number(modelData.bz).toFixed(1)) : "OFFLINE"
                                                color: (!modelData.active && studioController.sourceActive) ? Theme.errorRed : (index === 0 ? Theme.textBright : Theme.textSecondary)
                                                font.family: Theme.fontMono; font.pixelSize: 11
                                            }
                                            Text { text: modelData.active ? Number(modelData.mag).toFixed(1) : "OFF"; color: modelData.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 14; font.weight: Font.Bold }
                                        }
                                    }
                                }
                            }
                            Item { Layout.fillHeight: true }
                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "ISO_THRESH: 15.0 uT"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                                Item { Layout.fillWidth: true }
                                Text { text: "CLIP: " + Math.max(50, studioController.peakMagUt).toFixed(1) + " uT"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                            }
                        }
                    }

                    // 3. SIM CONTROLS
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
                                Layout.fillWidth: true; spacing: 4
                                ToolChip {
                                    Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; horizPad: 4; minChipWidth: 36
                                    label: "[s:" + studioController.simStrength.toFixed(0) + "x]"
                                    onClicked: studioController.setSimStrength(studioController.simStrength < 2.5 ? 4.0 : (studioController.simStrength < 7.0 ? 12.0 : 1.0))
                                }
                                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; horizPad: 4; minChipWidth: 30; label: "[z-]"; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.max(12, studioController.simDipoleZMm - (studioController.simDipoleZMm > 60 ? 15 : 4))) }
                                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; horizPad: 4; minChipWidth: 30; label: "[z+]"; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.min(220, studioController.simDipoleZMm + (studioController.simDipoleZMm >= 60 ? 15 : 4))) }
                                ToolChip { Layout.fillWidth: true; buttonHeight: 26; fontSize: 11; horizPad: 4; minChipWidth: 34; label: "[reset]"; onClicked: studioController.resetSimulation() }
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

        // Left 8 cols: 3D Viewport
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
                        Text { text: "3D LIDAR VOXEL CLOUD · " + root.colormapName.toUpperCase(); color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: mobF3d.fitValid ? ("DIPOLE: (" + mobF3d.dipoleXMm.toFixed(1) + ", " + mobF3d.dipoleYMm.toFixed(1) + ", " + mobF3d.dipoleZMm.toFixed(1) + "mm)") : "AMBIENT"
                            color: mobF3d.fitValid ? Theme.warnAmber : Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11
                        }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 4
                    color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                    Field3DItem {
                        id: mobF3d
                        anchors.fill: parent
                        controller: studioController
                        quantityMode: root.quantityMode
                        colormapName: root.colormapName
                        showPointCloud: root.showPointCloud
                        showVectors: root.showVectors
                        showSensors: root.showSensors
                        showDipoleModel: root.showDipoleModel
                    }
                    PinchHandler {
                        target: null
                        grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.CanTakeOverFromHandlersOfSameType
                        property real startDist: 150.0
                        onActiveChanged: if (active) startDist = mobF3d.distanceMm
                        onActiveScaleChanged: if (active) mobF3d.setDistanceMm(startDist / Math.max(0.25, activeScale))
                    }
                }
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: 22; color: Theme.bgPanel
                    Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: Theme.borderSubtle }
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                        Text { text: "ORIGIN TRIAD: +X(R) +Y(G) +Z(B)"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                        Item { Layout.fillWidth: true }
                        Text { text: "AMBER: DIPOLE MARKER"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                    }
                }
            }
        }

        // Right 4 cols: Voxel & Camera Controls
        PanelCard {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 4
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 8; spacing: 6
                Text { text: "VOXEL CONTROLS"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                ColumnLayout {
                    Layout.fillWidth: true; Layout.fillHeight: true; spacing: 4
                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                        RowLayout { anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; Text { text: "PEAK VOXEL"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Item { Layout.fillWidth: true } Text { text: studioController.peakMagUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold } }
                    }
                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                        RowLayout { anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; Text { text: "FIT Z / R²"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Item { Layout.fillWidth: true } Text { text: mobF3d.fitValid ? (mobF3d.dipoleZMm.toFixed(1) + "mm · " + mobF3d.dipoleR2.toFixed(2)) : "---"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold } }
                    }
                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true; color: Theme.bgPanelElevated; border.width: 1; border.color: Theme.borderSubtle
                        RowLayout { anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; Text { text: "DIST / AZ"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 } Item { Layout.fillWidth: true } Text { text: mobF3d.distanceMm.toFixed(0) + "mm · " + mobF3d.azimuthDeg.toFixed(0) + "°"; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11 } }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true; Layout.fillHeight: false; spacing: 4
                    Repeater {
                        model: [{ id: "mag", lbl: "|B|" }, { id: "bx", lbl: "Bx" }, { id: "by", lbl: "By" }, { id: "bz", lbl: "Bz" }]
                        delegate: ToolChip {
                            Layout.fillWidth: true; buttonHeight: 24; fontSize: 10; horizPad: 4; minChipWidth: 28
                            active: root.quantityMode === modelData.id; label: modelData.lbl
                            onClicked: root.quantityMode = modelData.id
                        }
                    }
                }

                GridLayout {
                    Layout.fillWidth: true; Layout.fillHeight: false; columns: 3; columnSpacing: 4; rowSpacing: 4
                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 10; active: root.showPointCloud; label: "[pts]"; onClicked: root.showPointCloud = !root.showPointCloud }
                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 10; active: root.showVectors; label: "[vec]"; onClicked: root.showVectors = !root.showVectors }
                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 10; active: root.showSensors; label: "[sns]"; onClicked: root.showSensors = !root.showSensors }
                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 10; active: root.showDipoleModel; label: "[dip]"; onClicked: root.showDipoleModel = !root.showDipoleModel }
                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 10; label: root.colormapName.slice(0,3); onClicked: root.cycleColormap() }
                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 10; label: "[rst]"; onClicked: mobF3d.resetCamera() }
                }

                RowLayout {
                    Layout.fillWidth: true; Layout.fillHeight: false; spacing: 4
                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 10; label: "[top]"; onClicked: mobF3d.setViewPreset("top") }
                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 10; label: "[front]"; onClicked: mobF3d.setViewPreset("front") }
                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 10; label: "[+]"; onClicked: mobF3d.zoomBy(-20) }
                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 10; label: "[-]"; onClicked: mobF3d.zoomBy(20) }
                }
            }
        }
    }

    // =========================================================================
    // 3. NARROW PORTRAIT FALLBACK (e.g. 412x820)
    // =========================================================================
    ColumnLayout {
        anchors.fill: parent
        visible: root.isNarrowPortrait
        spacing: 0

        Flow {
            Layout.fillWidth: true; Layout.margins: 8; spacing: 5
            ToolChip { label: "iso"; buttonHeight: 26; fontSize: 11; onClicked: portF3d.setViewPreset("iso") }
            ToolChip { label: "top"; buttonHeight: 26; fontSize: 11; onClicked: portF3d.setViewPreset("top") }
            ToolChip { label: "front"; buttonHeight: 26; fontSize: 11; onClicked: portF3d.setViewPreset("front") }
            ToolChip { label: "pts"; active: root.showPointCloud; buttonHeight: 26; fontSize: 11; onClicked: root.showPointCloud = !root.showPointCloud }
            ToolChip { label: "vec"; active: root.showVectors; buttonHeight: 26; fontSize: 11; onClicked: root.showVectors = !root.showVectors }
            ToolChip { label: "lut:" + root.colormapName; buttonHeight: 26; fontSize: 11; onClicked: root.cycleColormap() }
        }

        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            Field3DItem {
                id: portF3d
                anchors.fill: parent
                controller: studioController
                quantityMode: root.quantityMode
                colormapName: root.colormapName
                showPointCloud: root.showPointCloud
                showVectors: root.showVectors
                showSensors: root.showSensors
                showDipoleModel: root.showDipoleModel
            }
            PinchHandler {
                target: null
                grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.CanTakeOverFromHandlersOfSameType
                property real startDist: 150.0
                onActiveChanged: if (active) startDist = portF3d.distanceMm
                onActiveScaleChanged: if (active) portF3d.setDistanceMm(startDist / Math.max(0.25, activeScale))
            }
            PanelCard {
                highlighted: true; anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 8
                width: pInf.implicitWidth + 16; height: pInf.implicitHeight + 12
                Column {
                    id: pInf; anchors.centerIn: parent; spacing: 2
                    Text { text: "VOXELS: " + portF3d.pointCount + " · AZ " + portF3d.azimuthDeg.toFixed(0) + "°"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                    Text { text: portF3d.fitValid ? ("Dipole (" + portF3d.dipoleXMm.toFixed(1) + "," + portF3d.dipoleYMm.toFixed(1) + "," + portF3d.dipoleZMm.toFixed(1) + ") R²=" + portF3d.dipoleR2.toFixed(2)) : "Ambient (<3 uT)"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 12; font.weight: Font.Bold }
                }
            }
        }
    }
}
