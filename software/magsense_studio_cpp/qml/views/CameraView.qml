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
    property bool dualHeatmaps: true
    property string quantityMode: "mag"
    property string colormapName: "Inferno"
    property string interpMode: "Hybrid"
    property bool showVectors: true
    property bool showContours: false
    property bool showHull: false
    property double fovSpanMm: 60.0
    property bool logScale: false
    property bool showDipoleOverlay: true

    function setDesktopFovSpan(spanMm) {
        fovSpanMm = spanMm
        deskCam.fovHalfExtentMm = spanMm * 0.5
        deskPol.fovHalfExtentMm = spanMm * 0.5
        if (spanMm > 70.0 && !logScale) {
            logScale = true
        }
    }

    // Ring history for Desktop Real-Time |B| Trace (S0 + Array Mean)
    property var s0Trace: []
    property var meanTrace: []
    readonly property int maxTracePts: 96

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

    function cycleInterp() {
        if (interpMode === "Hybrid") interpMode = "RBF"
        else if (interpMode === "RBF") interpMode = "Bicubic"
        else interpMode = "Hybrid"
    }

    function cycleColormap() {
        if (colormapName === "Inferno") colormapName = "Turbo"
        else if (colormapName === "Turbo") colormapName = "Viridis"
        else if (colormapName === "Viridis") colormapName = "WhiteHot"
        else colormapName = "Inferno"
    }

    function simScenarioLabel() {
        var idx = studioController.simScenario
        return (idx >= 0 && idx < scenarioNames.length) ? scenarioNames[idx] : "dipole_field"
    }

    function activeCam() {
        if (isNarrowPortrait) return portCam
        if (isMobileLandscape) return mobCam
        return deskCam
    }

    function activePol() {
        if (isNarrowPortrait) return portPol
        if (isMobileLandscape) return mobPol
        return deskPol
    }

    Connections {
        target: studioController
        function onUiRefreshTick() {
            if (!root.visible || root.isMobileLandscape || root.isNarrowPortrait) return
            var s0 = root.sensorAt(0)
            var s0Val = s0.active ? Number(s0.mag) : 0.0
            var rows = studioController.sensorRows
            var sum = 0.0
            var cnt = 0
            if (rows) {
                for (var i = 0; i < rows.length; ++i) {
                    if (rows[i].active) { sum += Number(rows[i].mag); ++cnt }
                }
            }
            var mVal = cnt > 0 ? (sum / cnt) : 0.0
            var a0 = root.s0Trace.slice()
            var am = root.meanTrace.slice()
            a0.push(s0Val)
            am.push(mVal)
            if (a0.length > root.maxTracePts) a0.shift()
            if (am.length > root.maxTracePts) am.shift()
            root.s0Trace = a0
            root.meanTrace = am
            if (profileCanvas.visible) profileCanvas.requestPaint()
            if (waveCanvas.visible) waveCanvas.requestPaint()
        }
    }

    // =========================================================================
    // 1. DESKTOP LAYOUT (>= 960x520)
    // =========================================================================
    ColumnLayout {
        anchors.fill: parent
        visible: !root.isMobileLandscape && !root.isNarrowPortrait
        spacing: 0

        // Compact Dual-Row Desktop Action Strip (fits 1280px+ cleanly without clipping)
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 68
            color: Theme.bgPanel
            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 12; anchors.rightMargin: 12; anchors.topMargin: 5; anchors.bottomMargin: 5
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true; spacing: 6
                    Text { text: "CH"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                    Repeater {
                        model: [
                            { id: "mag", lbl: "|B|" },
                            { id: "bx",  lbl: "Bx" },
                            { id: "by",  lbl: "By" },
                            { id: "bz",  lbl: "Bz" }
                        ]
                        delegate: ToolChip {
                            label: modelData.lbl
                            active: root.quantityMode === modelData.id
                            buttonHeight: 24; fontSize: 12; horizPad: 8; minChipWidth: 36
                            onClicked: root.quantityMode = modelData.id
                        }
                    }

                    Text { text: "|"; color: Theme.borderSubtle; font.family: Theme.fontMono; font.pixelSize: 12 }
                    ToolChip { label: "interp:" + root.interpMode; buttonHeight: 24; fontSize: 12; onClicked: root.cycleInterp() }
                    ToolChip { label: "lut:" + root.colormapName; buttonHeight: 24; fontSize: 12; onClicked: root.cycleColormap() }
                    ToolChip { label: "log"; active: root.logScale; buttonHeight: 24; fontSize: 12; onClicked: root.logScale = !root.logScale }

                    Item { Layout.fillWidth: true }

                    ToolChip { label: "dual"; active: root.dualHeatmaps; buttonHeight: 24; fontSize: 12; onClicked: root.dualHeatmaps = !root.dualHeatmaps }
                    ToolChip { label: "vec"; active: root.showVectors; buttonHeight: 24; fontSize: 12; onClicked: root.showVectors = !root.showVectors }
                    ToolChip { label: "iso"; active: root.showContours; buttonHeight: 24; fontSize: 12; onClicked: root.showContours = !root.showContours }
                    ToolChip { label: "hull"; active: root.showHull; buttonHeight: 24; fontSize: 12; onClicked: root.showHull = !root.showHull }
                    ToolChip { label: "dock"; active: root.showDock; buttonHeight: 24; fontSize: 12; onClicked: root.showDock = !root.showDock }
                }

                RowLayout {
                    Layout.fillWidth: true; spacing: 6
                    Text { text: "FOV"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                    Repeater {
                        model: [60, 160, 320]
                        delegate: ToolChip {
                            label: modelData + "mm"
                            active: Math.abs((deskCam.fovHalfExtentMm * 2.0) - modelData) < 8.0
                            buttonHeight: 22; fontSize: 11; horizPad: 7; minChipWidth: 46
                            onClicked: root.setDesktopFovSpan(modelData)
                        }
                    }
                    ToolChip { label: "zoom-"; buttonHeight: 22; fontSize: 11; onClicked: { deskCam.zoomBy(1.30); deskPol.zoomBy(1.30) } }
                    ToolChip { label: "zoom+"; buttonHeight: 22; fontSize: 11; onClicked: { deskCam.zoomBy(0.77); deskPol.zoomBy(0.77) } }
                    ToolChip { label: "rst_view"; buttonHeight: 22; fontSize: 11; onClicked: { root.fovSpanMm = 60.0; deskCam.resetView(); deskPol.resetView() } }

                    Text { text: "|"; color: Theme.borderSubtle; font.family: Theme.fontMono; font.pixelSize: 11 }
                    ToolChip { label: "mag_pin"; active: root.showDipoleOverlay; buttonHeight: 22; fontSize: 11; onClicked: root.showDipoleOverlay = !root.showDipoleOverlay }
                    ToolChip { label: "avg:" + studioController.oversampleCount + "x"; active: studioController.oversampleCount > 1; buttonHeight: 22; fontSize: 11; onClicked: studioController.cycleOversample() }
                    ToolChip {
                        label: studioController.sensorsEqualized ? "eq:ON" : "eq_arr"
                        active: studioController.sensorsEqualized
                        buttonHeight: 22; fontSize: 11
                        onClicked: studioController.sensorsEqualized ? studioController.clearEqualizeSensors() : studioController.equalizeSensors()
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        text: "CUR FOV " + (deskCam.fovHalfExtentMm * 2.0).toFixed(0) + "×" + (deskCam.fovHalfExtentMm * 2.0).toFixed(0) + "mm · Wheel Zoom · RMB Pan"
                        color: Theme.textMuted; font.family: Theme.fontMono; font.pixelSize: 11
                    }
                }
            }
        }

        // Main Split: Left Dual Heatmaps + Lower Plots | Right Dock
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Left/Center Workspace
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 12
                spacing: 12

                // Top Row: Side-by-side Heatmaps
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredHeight: 420
                    spacing: 12

                    // HEATMAP 1: Thermal Field Camera
                    PanelCard {
                        highlighted: true
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 0

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                                    Text { text: "THERMAL FIELD CAMERA · " + root.quantityMode.toUpperCase(); color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "PEAK"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                                    Text { text: deskCam.peakUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 6; spacing: 6

                                Rectangle {
                                    Layout.fillWidth: true; Layout.fillHeight: true
                                    color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                                    MagneticCameraItem {
                                        id: deskCam
                                        anchors.fill: parent; anchors.margins: 2
                                        controller: studioController
                                        quantityMode: root.quantityMode
                                        colormapName: root.colormapName
                                        interpMode: root.interpMode
                                        showVectors: root.showVectors
                                        showContours: root.showContours
                                        showHull: root.showHull
                                        logScale: root.logScale
                                        showDipoleOverlay: root.showDipoleOverlay
                                    }
                                }

                                // Snug Vertical Colorbar
                                ColumnLayout {
                                    Layout.fillHeight: true; Layout.preferredWidth: 42; spacing: 3
                                    Text { Layout.alignment: Qt.AlignHCenter; text: deskCam.lutMaxUt.toFixed(0); color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 12; font.weight: Font.Bold }
                                    Rectangle {
                                        Layout.alignment: Qt.AlignHCenter; Layout.fillHeight: true; width: 14
                                        border.width: 1; border.color: Theme.borderSubtle
                                        gradient: Gradient {
                                            GradientStop { position: 0.00; color: root.colormapName === "Turbo" ? "#B41612" : (root.colormapName === "Viridis" ? "#FDE725" : (root.colormapName === "WhiteHot" ? "#F8F8FA" : "#FCFFA4")) }
                                            GradientStop { position: 0.35; color: root.colormapName === "Turbo" ? "#D2E837" : (root.colormapName === "Viridis" ? "#5EC962" : (root.colormapName === "WhiteHot" ? "#AEAFB4" : "#F98E09")) }
                                            GradientStop { position: 0.70; color: root.colormapName === "Turbo" ? "#28D2AF" : (root.colormapName === "Viridis" ? "#21918C" : (root.colormapName === "WhiteHot" ? "#5E6066" : "#BC3754")) }
                                            GradientStop { position: 1.00; color: root.colormapName === "Turbo" ? "#30123B" : (root.colormapName === "Viridis" ? "#440154" : (root.colormapName === "WhiteHot" ? "#101012" : "#000004")) }
                                        }
                                    }
                                    Text { Layout.alignment: Qt.AlignHCenter; text: ((deskCam.lutMaxUt + deskCam.lutMinUt) * 0.5).toFixed(0); color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                                    Text { Layout.alignment: Qt.AlignHCenter; text: deskCam.lutMinUt.toFixed(0) + " uT"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 24; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                                    Text { text: "FOV " + (deskCam.fovHalfExtentMm * 2.0).toFixed(0) + "×" + (deskCam.fovHalfExtentMm * 2.0).toFixed(0) + "mm" + (root.logScale ? " · LOG" : ""); color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                    Item { Layout.fillWidth: true }
                                    Text {
                                        text: deskCam.dipoleLocked
                                              ? ("MAG (" + deskCam.dipoleXMm.toFixed(0) + "," + deskCam.dipoleYMm.toFixed(0) + "," + deskCam.dipoleZMm.toFixed(0) + ")mm")
                                              : ("INTERP: " + root.interpMode)
                                        color: deskCam.dipoleLocked ? Theme.warnAmber : Theme.textSecondary
                                        font.family: Theme.fontMono; font.pixelSize: 11
                                    }
                                }
                            }
                        }
                    }

                    // HEATMAP 2: N/S Polarity Map (Signed Bz)
                    PanelCard {
                        visible: root.dualHeatmaps
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 0

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                                    Text { text: "N/S POLARITY MAP · SIGNED Bz"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "S0 Bz"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                                    Text {
                                        text: root.s0.active ? ((root.s0.bz >= 0 ? "+" : "") + Number(root.s0.bz).toFixed(1) + " uT") : "---"
                                        color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 6; spacing: 6

                                Rectangle {
                                    Layout.fillWidth: true; Layout.fillHeight: true
                                    color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                                    MagneticCameraItem {
                                        id: deskPol
                                        anchors.fill: parent; anchors.margins: 2
                                        controller: studioController
                                        quantityMode: "bz"
                                        colormapName: "CoolWarm"
                                        interpMode: root.interpMode
                                        symmetricZero: true
                                        showVectors: false
                                        showContours: root.showContours
                                        showHull: root.showHull
                                        logScale: root.logScale
                                        showDipoleOverlay: root.showDipoleOverlay
                                    }
                                }

                                // CoolWarm Diverging Colorbar
                                ColumnLayout {
                                    Layout.fillHeight: true; Layout.preferredWidth: 44; spacing: 3
                                    Text { Layout.alignment: Qt.AlignHCenter; text: "+" + deskPol.lutMaxUt.toFixed(0); color: Theme.compassNorth; font.family: Theme.fontDisplay; font.pixelSize: 12; font.weight: Font.Bold }
                                    Rectangle {
                                        Layout.alignment: Qt.AlignHCenter; Layout.fillHeight: true; width: 14
                                        border.width: 1; border.color: Theme.borderSubtle
                                        gradient: Gradient {
                                            GradientStop { position: 0.00; color: "#B40426" }
                                            GradientStop { position: 0.25; color: "#F4987A" }
                                            GradientStop { position: 0.50; color: "#E6E8EC" }
                                            GradientStop { position: 0.75; color: "#8DB0FE" }
                                            GradientStop { position: 1.00; color: "#3B4CC0" }
                                        }
                                    }
                                    Text { Layout.alignment: Qt.AlignHCenter; text: "0"; color: Theme.textMuted; font.family: Theme.fontMono; font.pixelSize: 10 }
                                    Text { Layout.alignment: Qt.AlignHCenter; text: deskPol.lutMinUt.toFixed(0); color: Theme.compassSouth; font.family: Theme.fontDisplay; font.pixelSize: 11; font.weight: Font.Bold }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 24; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                                    Text { text: "LUT: COOLWARM (-S / 0 / +N)"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "SPAN: ±" + deskPol.lutMaxUt.toFixed(0) + " uT"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                }
                            }
                        }
                    }
                }

                // Bottom Row: Spatial Profile (Y=0) + Real-Time |B| Trace
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 168
                    Layout.maximumHeight: 190
                    spacing: 12

                    // Spatial Profile across X-axis sensors (S4 -> S0 -> S3)
                    PanelCard {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        ColumnLayout {
                            anchors.fill: parent; spacing: 0
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 26; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                                    Text { text: "SPATIAL PROFILE (X-AXIS Y=0mm)"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "S4(-14) · S0(0) · S3(+14)"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                }
                            }
                            Rectangle {
                                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 6
                                color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                                Canvas {
                                    id: profileCanvas
                                    anchors.fill: parent
                                    onPaint: {
                                        if (width <= 0 || height <= 0) return
                                        var ctx = getContext("2d")
                                        ctx.fillStyle = "#0A0A0B"
                                        ctx.fillRect(0, 0, width, height)
                                        ctx.strokeStyle = "#1A1C1F"
                                        ctx.lineWidth = 1
                                        for (var y = 24; y < height; y += 24) {
                                            ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(width, y); ctx.stroke()
                                        }
                                        for (var x = width * 0.25; x < width; x += width * 0.25) {
                                            ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, height); ctx.stroke()
                                        }
                                        var s4 = root.sensorAt(4), s0 = root.sensorAt(0), s3 = root.sensorAt(3)
                                        var mags = [Number(s4.mag), Number(s0.mag), Number(s3.mag)]
                                        var bzs  = [Number(s4.bz),  Number(s0.bz),  Number(s3.bz)]
                                        var maxV = Math.max(60.0, mags[0], mags[1], mags[2], Math.abs(bzs[0]), Math.abs(bzs[1]), Math.abs(bzs[2])) * 1.15
                                        var xs = [width * 0.14, width * 0.5, width * 0.86]

                                        // |B| curve (warm amber/white)
                                        ctx.strokeStyle = "#FFFFFF"
                                        ctx.lineWidth = 2
                                        ctx.beginPath()
                                        for (var i = 0; i < 3; ++i) {
                                            var py = height - 12 - (mags[i] / maxV) * (height - 24)
                                            if (i === 0) ctx.moveTo(xs[i], py); else ctx.lineTo(xs[i], py)
                                        }
                                        ctx.stroke()

                                        // Bz curve (cool blue)
                                        ctx.strokeStyle = "#60A5FA"
                                        ctx.lineWidth = 1.5
                                        ctx.beginPath()
                                        for (var j = 0; j < 3; ++j) {
                                            var py2 = height * 0.55 - (bzs[j] / maxV) * (height * 0.42)
                                            if (j === 0) ctx.moveTo(xs[j], py2); else ctx.lineTo(xs[j], py2)
                                        }
                                        ctx.stroke()

                                        // Sensor node dots
                                        for (var k = 0; k < 3; ++k) {
                                            var pyDot = height - 12 - (mags[k] / maxV) * (height - 24)
                                            ctx.fillStyle = "#FFFFFF"
                                            ctx.beginPath(); ctx.arc(xs[k], pyDot, 3, 0, Math.PI * 2); ctx.fill()
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Real-Time |B| Trace
                    PanelCard {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        ColumnLayout {
                            anchors.fill: parent; spacing: 0
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 26; color: Theme.bgPanel
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                                    Text { text: "REAL-TIME |B| TRACE (" + studioController.actualRateHz.toFixed(1) + " Hz)"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "PK_HOLD " + studioController.peakHoldUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold }
                                }
                            }
                            Rectangle {
                                Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 6
                                color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                                Canvas {
                                    id: waveCanvas
                                    anchors.fill: parent
                                    onPaint: {
                                        if (width <= 0 || height <= 0) return
                                        var ctx = getContext("2d")
                                        ctx.fillStyle = "#0A0A0B"
                                        ctx.fillRect(0, 0, width, height)
                                        ctx.strokeStyle = "#1A1C1F"
                                        ctx.lineWidth = 1
                                        for (var y = 24; y < height; y += 24) {
                                            ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(width, y); ctx.stroke()
                                        }
                                        var arr0 = root.s0Trace
                                        var arrM = root.meanTrace
                                        if (!arr0 || arr0.length < 2) return
                                        var maxV = 40.0
                                        for (var i = 0; i < arr0.length; ++i) maxV = Math.max(maxV, arr0[i], arrM[i])
                                        maxV *= 1.15

                                        // Array mean trace (secondary gray)
                                        ctx.strokeStyle = "#6B727D"
                                        ctx.lineWidth = 1.3
                                        ctx.beginPath()
                                        for (var m = 0; m < arrM.length; ++m) {
                                            var xm = (m / Math.max(1, root.maxTracePts - 1)) * width
                                            var ym = height - 8 - (arrM[m] / maxV) * (height - 16)
                                            if (m === 0) ctx.moveTo(xm, ym); else ctx.lineTo(xm, ym)
                                        }
                                        ctx.stroke()

                                        // S0 trace (bright white)
                                        ctx.strokeStyle = "#FFFFFF"
                                        ctx.lineWidth = 2
                                        ctx.beginPath()
                                        for (var j = 0; j < arr0.length; ++j) {
                                            var x0 = (j / Math.max(1, root.maxTracePts - 1)) * width
                                            var y0 = height - 8 - (arr0[j] / maxV) * (height - 16)
                                            if (j === 0) ctx.moveTo(x0, y0); else ctx.lineTo(x0, y0)
                                        }
                                        ctx.stroke()
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // RIGHT DOCK (360px, ScrollView fallback for shorter windows)
            Rectangle {
                visible: root.showDock
                Layout.preferredWidth: 360
                Layout.fillHeight: true
                color: Theme.bgPanel
                Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: Theme.borderSubtle }

                ScrollView {
                    anchors.fill: parent
                    clip: true
                    contentWidth: availableWidth

                    ColumnLayout {
                        width: parent.width
                        spacing: 10

                        // 1. EARTH POLE COMPASS
                        PanelCard {
                            cornerRadius: Theme.radiusControl
                            color: Theme.bgPanelElevated
                            highlighted: studioController.compassCalibrating || studioController.compassCalibrated
                            Layout.fillWidth: true; Layout.leftMargin: 10; Layout.rightMargin: 10; Layout.topMargin: 10
                            Layout.preferredHeight: 176

                            ColumnLayout {
                                anchors.fill: parent; anchors.margins: 8; spacing: 6
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text { text: "EARTH POLE COMPASS"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    ToolChip {
                                        label: studioController.compassCalibrating ? "save_360" : "spin_cal"
                                        active: studioController.compassCalibrating
                                        warningTone: studioController.compassCalibrating
                                        buttonHeight: 22; fontSize: 10; horizPad: 6; minChipWidth: 44
                                        onClicked: studioController.toggleCompassCalibration()
                                    }
                                    ToolChip {
                                        visible: studioController.compassCalibrated
                                        label: "clr"; buttonHeight: 22; fontSize: 10; horizPad: 6; minChipWidth: 30
                                        onClicked: studioController.clearCompassCalibration()
                                    }
                                }
                                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    Layout.fillWidth: true; Layout.fillHeight: true; spacing: 10
                                    CompassItem { Layout.preferredWidth: 130; Layout.preferredHeight: 130; controller: studioController }
                                    ColumnLayout {
                                        Layout.fillWidth: true; spacing: 6
                                        Column {
                                            Text { text: "AZIMUTH"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                            Text { text: studioController.sourceActive ? (studioController.compassHeadingDeg.toFixed(1) + "° " + studioController.compassCardinal) : "---"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 20; font.weight: Font.Bold }
                                        }
                                        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                                        RowLayout {
                                            Layout.fillWidth: true; spacing: 8
                                            Column {
                                                Layout.fillWidth: true
                                                Text { text: "Bh"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                                Text { text: studioController.earthHorizUt.toFixed(1) + " uT"; color: Theme.textPrimary; font.family: Theme.fontDisplay; font.pixelSize: 14; font.weight: Font.Bold }
                                            }
                                            Column {
                                                Layout.fillWidth: true
                                                Text { text: "Dip"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                                Text { text: (studioController.earthDipDeg >= 0 ? "+" : "") + studioController.earthDipDeg.toFixed(1) + "°"; color: Theme.textPrimary; font.family: Theme.fontDisplay; font.pixelSize: 14; font.weight: Font.Bold }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // 2. 5-SENSOR CROSS ARRAY (S0 Featured + S1..S4 2x2 Grid)
                        ColumnLayout {
                            Layout.fillWidth: true; Layout.leftMargin: 10; Layout.rightMargin: 10; spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "5-SENSOR CROSS ARRAY"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text { text: "UNIT: uT"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }

                            // S0 Center Featured
                            Rectangle {
                                Layout.fillWidth: true; height: 52; radius: Theme.radiusControl
                                color: Theme.bgPanelElevated
                                border.width: 1; border.color: (root.s0.active || !studioController.sourceActive) ? Theme.borderActive : Theme.errorRed
                                Column {
                                    anchors.fill: parent; anchors.margins: 7; spacing: 3
                                    RowLayout {
                                        width: parent.width
                                        RowLayout {
                                            spacing: 5
                                            Rectangle { width: 7; height: 7; color: root.s0.active ? Theme.textBright : Theme.errorRed }
                                            Text { text: "S0 Center"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                        }
                                        Item { Layout.fillWidth: true }
                                        Text { text: root.s0.active ? (Number(root.s0.mag).toFixed(1) + " uT") : "OFFLINE"; color: root.s0.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 16; font.weight: Font.Bold }
                                    }
                                    Text {
                                        text: root.s0.active ? ("Bx:" + (root.s0.bx >= 0 ? "+" : "") + Number(root.s0.bx).toFixed(1) + "  By:" + (root.s0.by >= 0 ? "+" : "") + Number(root.s0.by).toFixed(1) + "  Bz:" + (root.s0.bz >= 0 ? "+" : "") + Number(root.s0.bz).toFixed(1)) : "check SPI/CS"
                                        color: root.s0.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontMono; font.pixelSize: 11
                                    }
                                }
                            }

                            // S1..S4 2x2 Grid
                            GridLayout {
                                Layout.fillWidth: true; columns: 2; columnSpacing: 6; rowSpacing: 6
                                Repeater {
                                    model: [1, 2, 3, 4]
                                    delegate: Rectangle {
                                        readonly property var s: root.sensorAt(modelData)
                                        Layout.fillWidth: true; Layout.preferredHeight: 48; radius: Theme.radiusControl
                                        color: Theme.bgPanelElevated
                                        border.width: 1; border.color: (s.active || !studioController.sourceActive) ? Theme.borderSubtle : Theme.errorRed
                                        Column {
                                            anchors.fill: parent; anchors.margins: 6; spacing: 2
                                            RowLayout {
                                                width: parent.width
                                                Text { text: "S" + s.index + " " + s.name; color: (s.active || !studioController.sourceActive) ? Theme.textPrimary : Theme.errorRed; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                                                Item { Layout.fillWidth: true }
                                                Text { text: s.active ? Number(s.mag).toFixed(1) : "OFF"; color: s.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 14; font.weight: Font.Bold }
                                            }
                                            Text {
                                                text: s.active ? (Number(s.bx).toFixed(0) + "/" + Number(s.by).toFixed(0) + "/" + Number(s.bz).toFixed(0)) : "OFFLINE"
                                                color: s.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontMono; font.pixelSize: 11
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // 3. PROBE READOUT
                        PanelCard {
                            cornerRadius: Theme.radiusControl
                            color: Theme.bgPanelElevated
                            Layout.fillWidth: true; Layout.leftMargin: 10; Layout.rightMargin: 10
                            Layout.preferredHeight: 122

                            ColumnLayout {
                                anchors.fill: parent; anchors.margins: 8; spacing: 6
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text { text: "PROBE READOUT"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "X:" + deskCam.probeXMm.toFixed(1) + " Y:" + deskCam.probeYMm.toFixed(1) + "mm"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                }
                                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Column {
                                        Text { text: "TOTAL"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                        Text { text: deskCam.probeValueUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 22; font.weight: Font.Bold }
                                    }
                                    Item { Layout.fillWidth: true }
                                    ColumnLayout {
                                        spacing: 0
                                        Text { Layout.alignment: Qt.AlignRight; text: "|GRAD|"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                        Text { Layout.alignment: Qt.AlignRight; text: deskCam.probeGradUtMm.toFixed(2) + " uT/mm"; color: Theme.textPrimary; font.family: Theme.fontDisplay; font.pixelSize: 14; font.weight: Font.Bold }
                                    }
                                }
                                Text {
                                    text: deskCam.probeProvenance + " (" + deskCam.probeConfidencePct.toFixed(0) + "% conf)"
                                    color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11
                                }
                            }
                        }

                        // 4. SIM & RATE CONTROLS
                        PanelCard {
                            cornerRadius: Theme.radiusControl
                            color: Theme.bgPanelElevated
                            Layout.fillWidth: true; Layout.leftMargin: 10; Layout.rightMargin: 10; Layout.bottomMargin: 10
                            Layout.preferredHeight: simDockCol.implicitHeight + 16

                            ColumnLayout {
                                id: simDockCol
                                anchors.fill: parent; anchors.margins: 8; spacing: 6
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text { text: "SIM & RATE CONTROLS"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 12; font.weight: Font.Bold }
                                    Item { Layout.fillWidth: true }
                                    Text { text: root.simScenarioLabel(); color: Theme.warnAmber; font.family: Theme.fontMono; font.pixelSize: 11 }
                                }
                                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                                Flow {
                                    Layout.fillWidth: true; spacing: 4
                                    Repeater {
                                        model: [50, 100, 200, 500, 1000]
                                        delegate: ToolChip {
                                            label: modelData + "Hz"; active: studioController.requestedRateHz === modelData
                                            buttonHeight: 22; fontSize: 10; horizPad: 6; minChipWidth: 40
                                            onClicked: studioController.setSampleRateHz(modelData)
                                        }
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text { text: "STR " + studioController.simStrength.toFixed(2) + "x"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "Z " + studioController.simDipoleZMm.toFixed(1) + " mm"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                                }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 4
                                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 11; horizPad: 4; minChipWidth: 32; label: "[scen]"; onClicked: studioController.setSimScenario((studioController.simScenario + 1) % 5) }
                                    ToolChip {
                                        Layout.fillWidth: true; buttonHeight: 24; fontSize: 11; horizPad: 4; minChipWidth: 34
                                        label: "[s:" + studioController.simStrength.toFixed(0) + "x]"
                                        onClicked: studioController.setSimStrength(studioController.simStrength < 2.5 ? 4.0 : (studioController.simStrength < 7.0 ? 10.0 : 1.0))
                                    }
                                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 11; horizPad: 4; minChipWidth: 30; label: "[z-]"; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.max(12, studioController.simDipoleZMm - (studioController.simDipoleZMm > 60 ? 15 : 4))) }
                                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 11; horizPad: 4; minChipWidth: 30; label: "[z+]"; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.min(200, studioController.simDipoleZMm + (studioController.simDipoleZMm >= 60 ? 15 : 4))) }
                                    ToolChip { Layout.fillWidth: true; buttonHeight: 24; fontSize: 11; horizPad: 4; minChipWidth: 30; label: "[rst]"; onClicked: studioController.resetSimulation() }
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

            // COL 1 (~34%): Primary Thermal Heatmap + Colorbar + Quantity Chips
            PanelCard {
                highlighted: true
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 34

                ColumnLayout {
                    anchors.fill: parent; spacing: 0

                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 24; color: Theme.bgPanel
                        Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            Text { text: "THERMAL " + root.quantityMode.toUpperCase(); color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                            Item { Layout.fillWidth: true }
                            Text { text: mobCam.peakUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 4; spacing: 4
                        Rectangle {
                            Layout.fillWidth: true; Layout.fillHeight: true
                            color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                            MagneticCameraItem {
                                id: mobCam
                                anchors.fill: parent; anchors.margins: 1
                                controller: studioController
                                quantityMode: root.quantityMode
                                colormapName: root.colormapName
                                interpMode: root.interpMode
                                showVectors: root.showVectors
                                showContours: root.showContours
                                showHull: root.showHull
                            }
                        }
                        ColumnLayout {
                            Layout.fillHeight: true; Layout.preferredWidth: 26; spacing: 2
                            Text { Layout.alignment: Qt.AlignHCenter; text: mobCam.lutMaxUt.toFixed(0); color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.Bold }
                            Rectangle {
                                Layout.alignment: Qt.AlignHCenter; Layout.fillHeight: true; width: 10; border.width: 1; border.color: Theme.borderSubtle
                                gradient: Gradient {
                                    GradientStop { position: 0.00; color: root.colormapName === "Turbo" ? "#B41612" : (root.colormapName === "Viridis" ? "#FDE725" : (root.colormapName === "WhiteHot" ? "#F8F8FA" : "#FCFFA4")) }
                                    GradientStop { position: 0.35; color: root.colormapName === "Turbo" ? "#D2E837" : (root.colormapName === "Viridis" ? "#5EC962" : (root.colormapName === "WhiteHot" ? "#AEAFB4" : "#F98E09")) }
                                    GradientStop { position: 0.70; color: root.colormapName === "Turbo" ? "#28D2AF" : (root.colormapName === "Viridis" ? "#21918C" : (root.colormapName === "WhiteHot" ? "#5E6066" : "#BC3754")) }
                                    GradientStop { position: 1.00; color: root.colormapName === "Turbo" ? "#30123B" : (root.colormapName === "Viridis" ? "#440154" : (root.colormapName === "WhiteHot" ? "#101012" : "#000004")) }
                                }
                            }
                            Text { Layout.alignment: Qt.AlignHCenter; text: mobCam.lutMinUt.toFixed(0); color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanel
                        Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: Theme.borderSubtle }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 4; anchors.rightMargin: 4; spacing: 3
                            Repeater {
                                model: [{ id: "mag", lbl: "|B|" }, { id: "bx", lbl: "Bx" }, { id: "by", lbl: "By" }, { id: "bz", lbl: "Bz" }]
                                delegate: ToolChip {
                                    label: modelData.lbl; active: root.quantityMode === modelData.id
                                    buttonHeight: 22; fontSize: 10; horizPad: 5; minChipWidth: 28
                                    onClicked: root.quantityMode = modelData.id
                                }
                            }
                            Item { Layout.fillWidth: true }
                            ToolChip { label: root.interpMode.slice(0, 3); buttonHeight: 22; fontSize: 10; horizPad: 5; minChipWidth: 34; onClicked: root.cycleInterp() }
                            ToolChip { label: root.colormapName.slice(0, 3); buttonHeight: 22; fontSize: 10; horizPad: 5; minChipWidth: 34; onClicked: root.cycleColormap() }
                        }
                    }
                }
            }

            // COL 2 (~34%): Polarity Map + CoolWarm Bar + Probe Readout
            PanelCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 34

                ColumnLayout {
                    anchors.fill: parent; spacing: 0

                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 24; color: Theme.bgPanel
                        Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            Text { text: "POLARITY Bz"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: root.s0.active ? ((root.s0.bz >= 0 ? "+" : "") + Number(root.s0.bz).toFixed(1) + " uT") : "---"
                                color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: 4; spacing: 4
                        Rectangle {
                            Layout.fillWidth: true; Layout.fillHeight: true
                            color: Theme.bgCanvas; border.width: 1; border.color: Theme.borderSubtle
                            MagneticCameraItem {
                                id: mobPol
                                anchors.fill: parent; anchors.margins: 1
                                controller: studioController
                                quantityMode: "bz"
                                colormapName: "CoolWarm"
                                interpMode: root.interpMode
                                symmetricZero: true
                                showVectors: false
                                showContours: root.showContours
                            }
                        }
                        ColumnLayout {
                            Layout.fillHeight: true; Layout.preferredWidth: 30; spacing: 2
                            Text { Layout.alignment: Qt.AlignHCenter; text: "+" + mobPol.lutMaxUt.toFixed(0); color: Theme.compassNorth; font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.Bold }
                            Rectangle {
                                Layout.alignment: Qt.AlignHCenter; Layout.fillHeight: true; width: 10; border.width: 1; border.color: Theme.borderSubtle
                                gradient: Gradient {
                                    GradientStop { position: 0.00; color: "#B40426" }
                                    GradientStop { position: 0.50; color: "#E6E8EC" }
                                    GradientStop { position: 1.00; color: "#3B4CC0" }
                                }
                            }
                            Text { Layout.alignment: Qt.AlignHCenter; text: mobPol.lutMinUt.toFixed(0); color: Theme.compassSouth; font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.Bold }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 28; color: Theme.bgPanelElevated
                        Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: Theme.borderSubtle }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            Text { text: "PROBE (" + mobCam.probeXMm.toFixed(0) + "," + mobCam.probeYMm.toFixed(0) + ")"; color: Theme.textSecondary; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                            Item { Layout.fillWidth: true }
                            Text { text: mobCam.probeValueUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 14; font.weight: Font.Bold }
                        }
                    }
                }
            }

            // COL 3 (~32%): Earth Compass + S0 Featured + S1..S4 2x2 Grid + Sim Drawer Trigger
            PanelCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 32

                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 4; spacing: 4

                    // Compact Earth Compass
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 80; radius: Theme.radiusControl
                        color: Theme.bgPanelElevated; border.width: 1; border.color: studioController.compassCalibrating ? Theme.warnAmber : Theme.borderSubtle
                        RowLayout {
                            anchors.fill: parent; anchors.margins: 4; spacing: 6
                            CompassItem { Layout.preferredWidth: 74; Layout.preferredHeight: 74; controller: studioController }
                            ColumnLayout {
                                Layout.fillWidth: true; spacing: 2
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        text: studioController.sourceActive ? (studioController.compassHeadingDeg.toFixed(1) + "°") : "---"
                                        color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 19; font.weight: Font.Bold
                                    }
                                    Item { Layout.fillWidth: true }
                                    ToolChip {
                                        label: studioController.compassCalibrating ? "save" : "cal"
                                        active: studioController.compassCalibrating
                                        warningTone: studioController.compassCalibrating
                                        buttonHeight: 20; fontSize: 10; horizPad: 5; minChipWidth: 32
                                        onClicked: studioController.toggleCompassCalibration()
                                    }
                                }
                                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text { text: "Bh:" + studioController.earthHorizUt.toFixed(1); color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                                    Item { Layout.fillWidth: true }
                                    Text { text: "Dip:" + (studioController.earthDipDeg >= 0 ? "+" : "") + studioController.earthDipDeg.toFixed(0) + "°"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 10 }
                                }
                            }
                        }
                    }

                    // S0 Featured
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 40; radius: Theme.radiusControl
                        color: Theme.bgPanelElevated; border.width: 1; border.color: (root.s0.active || !studioController.sourceActive) ? Theme.borderActive : Theme.errorRed
                        Column {
                            anchors.fill: parent; anchors.margins: 4; spacing: 1
                            RowLayout {
                                width: parent.width
                                Text { text: "■ S0 Center"; color: Theme.textBright; font.family: Theme.fontSans; font.pixelSize: 11; font.weight: Font.Bold }
                                Item { Layout.fillWidth: true }
                                Text { text: root.s0.active ? (Number(root.s0.mag).toFixed(1) + " uT") : "OFF"; color: root.s0.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold }
                            }
                            Text {
                                text: root.s0.active ? ("Bx:" + Number(root.s0.bx).toFixed(1) + " By:" + Number(root.s0.by).toFixed(1) + " Bz:" + Number(root.s0.bz).toFixed(1)) : "OFFLINE"
                                color: root.s0.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontMono; font.pixelSize: 10
                            }
                        }
                    }

                    // S1..S4 2x2 Grid (Zero Scroll)
                    GridLayout {
                        Layout.fillWidth: true; Layout.fillHeight: true; columns: 2; columnSpacing: 4; rowSpacing: 4
                        Repeater {
                            model: [
                                { idx: 1, shortName: "S1 Bot" },
                                { idx: 2, shortName: "S2 Top" },
                                { idx: 3, shortName: "S3 Rgt" },
                                { idx: 4, shortName: "S4 Lft" }
                            ]
                            delegate: Rectangle {
                                readonly property var s: root.sensorAt(modelData.idx)
                                Layout.fillWidth: true; Layout.fillHeight: true; radius: Theme.radiusControl
                                color: Theme.bgPanelElevated; border.width: 1; border.color: (s.active || !studioController.sourceActive) ? Theme.borderSubtle : Theme.errorRed
                                Column {
                                    anchors.centerIn: parent; width: parent.width - 8; spacing: 1
                                    RowLayout {
                                        width: parent.width
                                        Text { text: modelData.shortName; color: (s.active || !studioController.sourceActive) ? Theme.textPrimary : Theme.errorRed; font.family: Theme.fontSans; font.pixelSize: 10; font.weight: Font.Bold }
                                        Item { Layout.fillWidth: true }
                                        Text { text: s.active ? Number(s.mag).toFixed(1) : "OFF"; color: s.active ? Theme.textBright : Theme.errorRed; font.family: Theme.fontDisplay; font.pixelSize: 12; font.weight: Font.Bold }
                                    }
                                    Text {
                                        text: s.active ? (Number(s.bx).toFixed(0) + "/" + Number(s.by).toFixed(0) + "/" + Number(s.bz).toFixed(0)) : "OFFLINE"
                                        color: s.active ? Theme.textSecondary : Theme.errorRed; font.family: Theme.fontMono; font.pixelSize: 10
                                    }
                                }
                            }
                        }
                    }

                    // Sim Controls Drawer Trigger
                    ToolChip {
                        Layout.fillWidth: true; buttonHeight: 26; fontSize: 11
                        active: root.simDrawerOpen
                        label: "[sim controls: " + root.simScenarioLabel() + "]"
                        onClicked: root.simDrawerOpen = !root.simDrawerOpen
                    }
                }
            }
        }

        // Mobile Landscape Sim & Field Options Drawer Overlay
        Rectangle {
            visible: root.simDrawerOpen
            anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
            height: 46; color: Theme.bgPanel; border.width: 1; border.color: Theme.borderActive
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 4
                Text { text: root.simScenarioLabel(); color: Theme.warnAmber; font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.Bold }
                ToolChip { label: "[scen]"; buttonHeight: 26; fontSize: 10; horizPad: 5; onClicked: studioController.setSimScenario((studioController.simScenario + 1) % 5) }
                ToolChip { label: "Z-" ; buttonHeight: 26; fontSize: 10; horizPad: 5; minChipWidth: 28; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.max(12, studioController.simDipoleZMm - 2)) }
                Text { text: studioController.simDipoleZMm.toFixed(0) + "mm"; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 10 }
                ToolChip { label: "Z+"; buttonHeight: 26; fontSize: 10; horizPad: 5; minChipWidth: 28; onClicked: studioController.setSimDipolePos(studioController.simDipoleXMm, studioController.simDipoleYMm, Math.min(50, studioController.simDipoleZMm + 2)) }
                ToolChip { label: "vec"; active: root.showVectors; buttonHeight: 26; fontSize: 10; horizPad: 5; onClicked: root.showVectors = !root.showVectors }
                ToolChip { label: "iso"; active: root.showContours; buttonHeight: 26; fontSize: 10; horizPad: 5; onClicked: root.showContours = !root.showContours }
                ToolChip { label: "hull"; active: root.showHull; buttonHeight: 26; fontSize: 10; horizPad: 5; onClicked: root.showHull = !root.showHull }
                Item { Layout.fillWidth: true }
                ToolChip {
                    label: studioController.requestedRateHz + "Hz"
                    buttonHeight: 26; fontSize: 10; horizPad: 5
                    onClicked: {
                        var rates = [50, 100, 200, 500, 1000]
                        var idx = rates.indexOf(studioController.requestedRateHz)
                        studioController.setSampleRateHz(rates[(idx + 1) % rates.length])
                    }
                }
                ToolChip { label: "[close]"; active: true; buttonHeight: 26; fontSize: 10; horizPad: 5; onClicked: root.simDrawerOpen = false }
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
            spacing: 8

            Flow {
                Layout.fillWidth: true; Layout.margins: 8; spacing: 6
                Repeater {
                    model: [{ id: "mag", lbl: "|B|" }, { id: "bx", lbl: "Bx" }, { id: "by", lbl: "By" }, { id: "bz", lbl: "Bz" }]
                    delegate: ToolChip { label: modelData.lbl; active: root.quantityMode === modelData.id; onClicked: root.quantityMode = modelData.id }
                }
                ToolChip { label: "interp:" + root.interpMode; onClicked: root.cycleInterp() }
                ToolChip { label: "lut:" + root.colormapName; onClicked: root.cycleColormap() }
                ToolChip { label: "dual"; active: root.dualHeatmaps; onClicked: root.dualHeatmaps = !root.dualHeatmaps }
                ToolChip { label: "vec"; active: root.showVectors; onClicked: root.showVectors = !root.showVectors }
            }

            PanelCard {
                highlighted: true
                Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8
                Layout.preferredHeight: Math.min(340, width)
                ColumnLayout {
                    anchors.fill: parent; spacing: 0
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 24; color: Theme.bgPanel
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            Text { text: "THERMAL · " + root.quantityMode.toUpperCase(); color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                            Item { Layout.fillWidth: true }
                            Text { text: portCam.peakUt.toFixed(1) + " uT"; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold }
                        }
                    }
                    MagneticCameraItem {
                        id: portCam
                        Layout.fillWidth: true; Layout.fillHeight: true
                        controller: studioController
                        quantityMode: root.quantityMode
                        colormapName: root.colormapName
                        interpMode: root.interpMode
                        showVectors: root.showVectors
                        showContours: root.showContours
                    }
                }
            }

            PanelCard {
                visible: root.dualHeatmaps
                Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8
                Layout.preferredHeight: Math.min(340, width)
                ColumnLayout {
                    anchors.fill: parent; spacing: 0
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 24; color: Theme.bgPanel
                        Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: 8; text: "POLARITY Bz (CoolWarm)"; color: Theme.textBright; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.Bold }
                    }
                    MagneticCameraItem {
                        id: portPol
                        Layout.fillWidth: true; Layout.fillHeight: true
                        controller: studioController
                        quantityMode: "bz"
                        colormapName: "CoolWarm"
                        interpMode: root.interpMode
                        symmetricZero: true
                        showVectors: false
                        showContours: root.showContours
                    }
                }
            }

            PanelCard {
                Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8
                Layout.preferredHeight: 150
                RowLayout {
                    anchors.fill: parent; anchors.margins: 8; spacing: 10
                    CompassItem { Layout.preferredWidth: 120; Layout.preferredHeight: 120; controller: studioController }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 4
                        Text { text: "EARTH COMPASS"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 11 }
                        Text { text: studioController.compassHeadingDeg.toFixed(1) + "° " + studioController.compassCardinal; color: Theme.textBright; font.family: Theme.fontDisplay; font.pixelSize: 20; font.weight: Font.Bold }
                        Text { text: "PROBE: " + portCam.probeValueUt.toFixed(1) + " uT"; color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 12 }
                        ToolChip { label: studioController.compassCalibrating ? "save_360" : "spin_cal"; active: studioController.compassCalibrating; warningTone: studioController.compassCalibrating; buttonHeight: 24; fontSize: 11; onClicked: studioController.toggleCompassCalibration() }
                    }
                }
            }

            Item { Layout.preferredHeight: 8 }
        }
    }
}
