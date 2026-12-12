import QtQuick
import QtQuick.Layouts
import MagSense.Charts 1.0
import "../theme"
import "../components"

ColumnLayout {
    id: root
    spacing: 0

    // =========================================================================
    // 1. Workspace Sub-Header Bar (38 px)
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
                text: "3D SPATIAL FIELD INSPECTION"
                color: Theme.textOnSurface
                font.family: Theme.fontSans
                font.pixelSize: 12
                font.weight: Font.Bold
                font.letterSpacing: 0.6
            }

            Rectangle { width: 1; height: 14; color: Theme.hairlineBorder }

            Text {
                text: "RIG: MEGNITO-5X"
                color: Theme.textOnSurfaceVariant
                font.family: Theme.fontMono
                font.pixelSize: 10
            }
            Text { text: "|"; color: Theme.outline; font.pixelSize: 10; visible: root.width >= 1120 }
            Text {
                visible: root.width >= 1120
                text: "FOV: 60×60×45 MM"
                color: Theme.primaryFixed
                font.family: Theme.fontMono
                font.pixelSize: 10
            }

            Rectangle { width: 1; height: 14; color: Theme.hairlineBorder; visible: root.width >= 1120 }

            // Explicit Scientific Provenance Pill
            Rectangle {
                height: 20
                width: provTxt.implicitWidth + 14
                radius: Theme.radiusControl
                color: Theme.surfaceContainerHigh
                border.width: 1
                border.color: field3d.fitValid ? Qt.rgba(Theme.primary.r, Theme.primary.g, Theme.primary.b, 0.35) : Theme.hairlineBorder

                Text {
                    id: provTxt
                    anchors.centerIn: parent
                    text: field3d.fitValid
                          ? "● MEASURED (z=0) + DIPOLE MODEL (3D)"
                          : "● MEASURED ONLY (WEAK ANOMALY)"
                    color: field3d.fitValid ? Theme.primary : Theme.tertiary
                    font.family: Theme.fontMono
                    font.pixelSize: 9
                    font.weight: Font.Bold
                }
            }

            Item { Layout.fillWidth: true }

            // Projection Toggle: PERSP | ORTHO
            Rectangle {
                height: 24
                width: projRow.implicitWidth + 4
                radius: Theme.radiusControl
                color: Theme.surfaceContainerLowest
                border.width: 1
                border.color: Theme.hairlineBorder

                RowLayout {
                    id: projRow
                    anchors.centerIn: parent
                    spacing: 2
                    ActionButton {
                        label: "PERSP"
                        active: field3d.projectionMode === "persp"
                        buttonHeight: 20
                        fontSize: 9
                        onClicked: field3d.projectionMode = "persp"
                    }
                    ActionButton {
                        label: "ORTHO"
                        active: field3d.projectionMode === "ortho"
                        buttonHeight: 20
                        fontSize: 9
                        onClicked: field3d.projectionMode = "ortho"
                    }
                }
            }

            // Camera Angle Presets
            RowLayout {
                spacing: 3
                Repeater {
                    model: [
                        { id: "iso",   lbl: "ISO" },
                        { id: "top",   lbl: "TOP (XY)" },
                        { id: "front", lbl: "FRNT (XZ)" },
                        { id: "side",  lbl: "SIDE (YZ)" }
                    ]
                    delegate: ActionButton {
                        label: modelData.lbl
                        active: field3d.activePreset === modelData.id
                        buttonHeight: 22
                        fontSize: 9
                        onClicked: field3d.setViewPreset(modelData.id)
                    }
                }
                ActionButton {
                    label: "RESET"
                    buttonHeight: 22
                    fontSize: 9
                    onClicked: field3d.resetView()
                }
            }
        }
    }

    // =========================================================================
    // 2. Full-Bleed 3D Spatial Viewport + Floating HUDs
    // =========================================================================
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: "#07090d"
        clip: true

        Field3DPlotItem {
            id: field3d
            anchors.fill: parent
            controller: acqController
        }

        // Top-Left Floating Vertical Tool Rail (Interaction + Layers)
        Rectangle {
            anchors.left: parent.left
            anchors.leftMargin: 12
            anchors.top: parent.top
            anchors.topMargin: 12
            width: 44
            height: railCol.implicitHeight + 12
            radius: Theme.radiusCard
            color: Qt.rgba(Theme.surfaceContainerLow.r, Theme.surfaceContainerLow.g, Theme.surfaceContainerLow.b, 0.92)
            border.width: 1
            border.color: Theme.hairlineBorder
            z: 20

            ColumnLayout {
                id: railCol
                anchors.centerIn: parent
                spacing: 4

                // Interaction modes
                Repeater {
                    model: [
                        { id: "orbit", lbl: "ORB" },
                        { id: "pan",   lbl: "PAN" },
                        { id: "zoom",  lbl: "ZM" }
                    ]
                    delegate: ActionButton {
                        Layout.preferredWidth: 34
                        buttonHeight: 24
                        fontSize: 9
                        label: modelData.lbl
                        active: field3d.toolMode === modelData.id
                        onClicked: field3d.toolMode = modelData.id
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.hairlineBorder }

                // Scientific Layers
                ActionButton {
                    Layout.preferredWidth: 34; buttonHeight: 22; fontSize: 8
                    label: "VEC"; active: field3d.showQuivers
                    onClicked: field3d.showQuivers = !field3d.showQuivers
                }
                ActionButton {
                    Layout.preferredWidth: 34; buttonHeight: 22; fontSize: 8
                    label: "FLUX"; active: field3d.showFluxLoops
                    onClicked: field3d.showFluxLoops = !field3d.showFluxLoops
                }
                ActionButton {
                    Layout.preferredWidth: 34; buttonHeight: 22; fontSize: 8
                    label: "CLD"; active: field3d.showIsoCloud
                    onClicked: field3d.showIsoCloud = !field3d.showIsoCloud
                }
                ActionButton {
                    Layout.preferredWidth: 34; buttonHeight: 22; fontSize: 8
                    label: "CUT"; active: field3d.showSlicePlane
                    onClicked: field3d.showSlicePlane = !field3d.showSlicePlane
                }
                ActionButton {
                    Layout.preferredWidth: 34; buttonHeight: 22; fontSize: 8
                    label: "SRC"; active: field3d.showDipole
                    onClicked: field3d.showDipole = !field3d.showDipole
                }
                ActionButton {
                    Layout.preferredWidth: 34; buttonHeight: 22; fontSize: 8
                    label: "SNS"; active: field3d.showSensors
                    onClicked: field3d.showSensors = !field3d.showSensors
                }
                ActionButton {
                    Layout.preferredWidth: 34; buttonHeight: 22; fontSize: 8
                    label: "MAP"; active: field3d.showBaseHeatmap
                    onClicked: field3d.showBaseHeatmap = !field3d.showBaseHeatmap
                }
                ActionButton {
                    Layout.preferredWidth: 34; buttonHeight: 22; fontSize: 8
                    label: "ΔB"; active: field3d.showAnomalyOnly
                    onClicked: field3d.showAnomalyOnly = !field3d.showAnomalyOnly
                }
            }
        }

        // Top-Right 3D Orientation Triad Gizmo
        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.top: parent.top
            anchors.topMargin: 12
            width: 96
            height: 88
            radius: Theme.radiusCard
            color: Qt.rgba(Theme.surfaceContainerLow.r, Theme.surfaceContainerLow.g, Theme.surfaceContainerLow.b, 0.88)
            border.width: 1
            border.color: Theme.hairlineBorder
            z: 20

            Canvas {
                id: triadCanvas
                anchors.top: parent.top
                anchors.topMargin: 4
                anchors.horizontalCenter: parent.horizontalCenter
                width: 80
                height: 62

                Connections {
                    target: field3d
                    function onCameraChanged() { triadCanvas.requestPaint() }
                }

                onPaint: {
                    var ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    var az = field3d.azimuthDeg * Math.PI / 180.0
                    var el = field3d.elevationDeg * Math.PI / 180.0

                    // Camera basis vectors matching Field3DPlotItem
                    var cdx = Math.cos(el) * Math.cos(az)
                    var cdy = Math.cos(el) * Math.sin(az)
                    var cdz = Math.sin(el)
                    // right = (0,0,1) x cam_dir = (-cdy, cdx, 0) normalized
                    var rx = -cdy, ry = cdx, rz = 0.0
                    var rn = Math.sqrt(rx * rx + ry * ry)
                    if (rn < 1e-5) { rx = Math.sin(az); ry = -Math.cos(az); rn = 1.0 }
                    rx /= rn; ry /= rn
                    // up = cam_dir x right
                    var ux = cdy * rz - cdz * ry
                    var uy = cdz * rx - cdx * rz
                    var uz = cdx * ry - cdy * rx

                    var ox = width * 0.5, oy = height * 0.54
                    var axes = [
                        { vx: 1, vy: 0, vz: 0, col: "#FFB4AB", lbl: "+X" },
                        { vx: 0, vy: 1, vz: 0, col: "#9ECAFF", lbl: "+Y" },
                        { vx: 0, vy: 0, vz: 1, col: "#E2E8F0", lbl: "+Z" }
                    ]
                    ctx.lineWidth = 1.8
                    ctx.font = "bold 9px Consolas"
                    for (var i = 0; i < 3; i++) {
                        var a = axes[i]
                        var px = ox + (a.vx * rx + a.vy * ry + a.vz * rz) * 20
                        var py = oy - (a.vx * ux + a.vy * uy + a.vz * uz) * 20
                        ctx.strokeStyle = a.col
                        ctx.fillStyle = a.col
                        ctx.beginPath()
                        ctx.moveTo(ox, oy)
                        ctx.lineTo(px, py)
                        ctx.stroke()
                        ctx.beginPath()
                        ctx.arc(px, py, 2.2, 0, Math.PI * 2)
                        ctx.fill()
                        ctx.fillText(a.lbl, px + (px >= ox ? 3 : -14), py + (py <= oy ? -3 : 9))
                    }
                }
            }

            Text {
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 5
                anchors.horizontalCenter: parent.horizontalCenter
                text: "RIG COORD 1:1 MM"
                color: Theme.outline
                font.family: Theme.fontMono
                font.pixelSize: 8
            }
        }

        // Bottom-Left Floating Card: SCALAR FIELD / SLICING
        Rectangle {
            anchors.left: parent.left
            anchors.leftMargin: 12
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 12
            width: Math.min(310, parent.width * 0.30)
            height: sliceCol.implicitHeight + 18
            radius: Theme.radiusCard
            color: Qt.rgba(Theme.surfaceContainerLow.r, Theme.surfaceContainerLow.g, Theme.surfaceContainerLow.b, 0.93)
            border.width: 1
            border.color: Theme.hairlineBorder
            z: 20

            ColumnLayout {
                id: sliceCol
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                // Header
                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: "SCALAR FIELD / SLICING"
                        color: Theme.textOnSurface
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        Layout.fillWidth: true
                    }
                    ActionButton {
                        label: field3d.showAnomalyOnly ? "ΔB Anom" : "Total B"
                        active: field3d.showAnomalyOnly
                        buttonHeight: 20
                        fontSize: 9
                        onClicked: field3d.showAnomalyOnly = !field3d.showAnomalyOnly
                    }
                    ActionButton {
                        label: field3d.componentMode === "mag" ? "|B| Model" : (field3d.componentMode === "z" ? "Bz Model" : "Bxy Model")
                        active: true
                        buttonHeight: 20
                        fontSize: 9
                        onClicked: {
                            if (field3d.componentMode === "mag") field3d.componentMode = "z"
                            else if (field3d.componentMode === "z") field3d.componentMode = "xy"
                            else field3d.componentMode = "mag"
                        }
                    }
                }

                // Intensity Histogram Box + Interactive Point-Cloud Threshold Filter
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 122
                    radius: Theme.radiusControl
                    color: Theme.surfaceContainerLowest
                    border.width: 1
                    border.color: Theme.hairlineBorder

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 7
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: field3d.showIsoCloud ? ("3D POINT CLOUD (" + field3d.pointCloudCount + ")") : "3D MODEL INTENSITY"
                                color: Theme.outline
                                font.family: Theme.fontSans
                                font.pixelSize: 9
                                font.weight: Font.Bold
                                Layout.fillWidth: true
                            }
                            Text {
                                text: field3d.minUt.toFixed(1) + " – " + field3d.maxUt.toFixed(1) + " µT"
                                color: Theme.primaryFixed
                                font.family: Theme.fontMono
                                font.pixelSize: 10
                                font.weight: Font.Bold
                            }
                        }

                        // 16-bar scalar distribution histogram
                        Row {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 2

                            Repeater {
                                model: field3d.histBins
                                delegate: Item {
                                    width: (parent.width - 15 * 2) / 16
                                    height: parent.height
                                    property real normPos: index / 15.0
                                    property bool inWin: normPos >= field3d.filterMinFrac && normPos <= field3d.filterMaxFrac

                                    Rectangle {
                                        anchors.bottom: parent.bottom
                                        width: parent.width
                                        height: Math.max(2, modelData * (parent.height - 2))
                                        radius: 1
                                        opacity: inWin ? 0.95 : 0.22
                                        color: {
                                            if (index < 5) return "#5894D4"
                                            if (index < 10) return "#9ECAFF"
                                            if (index < 13) return "#FEB960"
                                            return "#FFB4AB"
                                        }
                                    }
                                }
                            }
                        }

                        // Interactive Cloud Filter Range (MIN / MAX fraction)
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Text { text: "WIN"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 8 }
                            StyledSlider {
                                Layout.fillWidth: true
                                from: 0.0; to: 0.90
                                value: field3d.filterMinFrac
                                onMoved: field3d.filterMinFrac = value
                            }
                            StyledSlider {
                                Layout.fillWidth: true
                                from: 0.10; to: 1.0
                                value: field3d.filterMaxFrac
                                onMoved: field3d.filterMaxFrac = value
                            }
                            Text {
                                text: Math.round(field3d.filterMinFrac * 100) + "-" + Math.round(field3d.filterMaxFrac * 100) + "%"
                                color: Theme.textOnSurfaceVariant
                                font.family: Theme.fontMono
                                font.pixelSize: 8
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "● Meas Min: " + field3d.measMinUt.toFixed(1) + " µT"
                                color: Theme.primary
                                font.family: Theme.fontMono
                                font.pixelSize: 9
                                Layout.fillWidth: true
                            }
                            Text {
                                text: "Meas Max: " + field3d.measMaxUt.toFixed(1) + " µT ●"
                                color: Theme.tertiary
                                font.family: Theme.fontMono
                                font.pixelSize: 9
                            }
                        }
                    }
                }

                // Spatial Cut Plane Normal & Slice Thickness
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 92
                    radius: Theme.radiusControl
                    color: Theme.surfaceContainerLowest
                    border.width: 1
                    border.color: Theme.hairlineBorder

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 7
                        spacing: 5

                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "CUT PLANE NORMAL"
                                color: Theme.outline
                                font.family: Theme.fontSans
                                font.pixelSize: 9
                                font.weight: Font.Bold
                                Layout.fillWidth: true
                            }
                            ActionButton {
                                label: "OBL"
                                active: Math.abs(field3d.cutNx - 0.71) < 0.05 && Math.abs(field3d.cutNz - 0.71) < 0.05
                                buttonHeight: 17; fontSize: 8
                                onClicked: field3d.setCutNormal(0.71, 0.0, 0.71)
                            }
                            ActionButton {
                                label: "XY"
                                active: field3d.cutNz > 0.95
                                buttonHeight: 17; fontSize: 8
                                onClicked: field3d.setCutNormal(0.0, 0.0, 1.0)
                            }
                            ActionButton {
                                label: "XZ"
                                active: field3d.cutNy > 0.95
                                buttonHeight: 17; fontSize: 8
                                onClicked: field3d.setCutNormal(0.0, 1.0, 0.0)
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Repeater {
                                model: [
                                    { axis: "Nx", val: field3d.cutNx },
                                    { axis: "Ny", val: field3d.cutNy },
                                    { axis: "Nz", val: field3d.cutNz }
                                ]
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    height: 20
                                    radius: Theme.radiusSm
                                    color: Theme.surfaceContainer
                                    border.width: 1
                                    border.color: Theme.hairlineBorder
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.axis + ": " + (modelData.val >= 0 ? "+" : "") + modelData.val.toFixed(2)
                                        color: Theme.textOnSurface
                                        font.family: Theme.fontMono
                                        font.pixelSize: 9
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Text {
                                text: "SLICE THICK"
                                color: Theme.outline
                                font.family: Theme.fontSans
                                font.pixelSize: 8
                                font.weight: Font.Bold
                            }
                            StyledSlider {
                                Layout.fillWidth: true
                                from: 4
                                to: 50
                                value: field3d.sliceThicknessMm
                                onMoved: field3d.sliceThicknessMm = value
                            }
                            Text {
                                text: field3d.sliceThicknessMm.toFixed(1) + "mm"
                                color: Theme.textOnSurface
                                font.family: Theme.fontMono
                                font.pixelSize: 9
                            }
                        }
                    }
                }

                // Model-Derived Inferred Dipole Fit Summary
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 46
                    radius: Theme.radiusControl
                    color: Theme.surfaceContainerLowest
                    border.width: 1
                    border.color: Qt.rgba(Theme.errorText.r, Theme.errorText.g, Theme.errorText.b, 0.35)

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 6

                        Rectangle { width: 7; height: 7; radius: 4; color: Theme.errorText }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Text {
                                text: "INFERRED DIPOLE (MODEL FIT)"
                                color: Theme.outline
                                font.family: Theme.fontSans
                                font.pixelSize: 8
                                font.weight: Font.Bold
                            }
                            Text {
                                text: field3d.fitValid
                                      ? (field3d.dipoleXMm >= 0 ? "+" : "") + field3d.dipoleXMm.toFixed(1) + ", " +
                                        (field3d.dipoleYMm >= 0 ? "+" : "") + field3d.dipoleYMm.toFixed(1) + ", " +
                                        field3d.dipoleZMm.toFixed(1) + " mm"
                                      : "Insufficient Anomaly (< 3 µT)"
                                color: Theme.textOnSurface
                                font.family: Theme.fontMono
                                font.pixelSize: 10
                                font.weight: Font.Bold
                            }
                        }

                        ColumnLayout {
                            spacing: 1
                            Text {
                                Layout.alignment: Qt.AlignRight
                                text: "CONF: " + field3d.dipoleConfidence.toFixed(1) + "%"
                                color: field3d.fitValid ? Theme.primary : Theme.outline
                                font.family: Theme.fontMono
                                font.pixelSize: 9
                                font.weight: Font.Bold
                            }
                            Text {
                                Layout.alignment: Qt.AlignRight
                                text: "±" + field3d.dipoleUncertaintyMm.toFixed(2) + "mm | RMS " + field3d.dipoleResidualUt.toFixed(2) + "µT"
                                color: Theme.textOnSurfaceVariant
                                font.family: Theme.fontMono
                                font.pixelSize: 8
                            }
                        }
                    }
                }
            }
        }

        // Bottom-Right Provenance & Volume Metadata Overlay
        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 12
            height: 36
            width: volMetaCol.implicitWidth + 16
            radius: Theme.radiusControl
            color: Qt.rgba(Theme.surfaceContainerLow.r, Theme.surfaceContainerLow.g, Theme.surfaceContainerLow.b, 0.85)
            border.width: 1
            border.color: Theme.hairlineBorder
            z: 20

            ColumnLayout {
                id: volMetaCol
                anchors.centerIn: parent
                spacing: 1
                Text {
                    Layout.alignment: Qt.AlignRight
                    text: "SPATIAL VOLUME: 90 × 90 × 45 MM  |  GRID: 15.0 MM/DIV"
                    color: Theme.textOnSurfaceVariant
                    font.family: Theme.fontMono
                    font.pixelSize: 9
                }
                Text {
                    Layout.alignment: Qt.AlignRight
                    text: "CYAN NODES = " + dashboardVM.activeCount + "/5 DIRECT SENSORS  /  3D FIELD = VARPRO DIPOLE MODEL"
                    color: Theme.primaryFixed
                    font.family: Theme.fontMono
                    font.pixelSize: 8
                }
            }
        }
    }

    // =========================================================================
    // 3. Bottom Telemetry & Geometry Control Strip (44 px)
    // =========================================================================
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 44
        color: Theme.surfaceContainerLow
        border.width: 1
        border.color: Theme.hairlineBorder

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 12

            Text {
                text: "PIPELINE:  " + field3d.renderMs.toFixed(1) + " ms  |  " +
                      field3d.pointCloudCount + " CLOUD PTS / " + field3d.quiverCount + " VEC" +
                      (field3d.capturedCloudCount > 0 ? ("  |  SCAN: " + field3d.capturedCloudCount) : "")
                color: Theme.primary
                font.family: Theme.fontMono
                font.pixelSize: 10
            }

            Text {
                visible: field3d.cloudNotice.length > 0 && root.width >= 1220
                text: field3d.cloudNotice
                color: Theme.tertiary
                font.family: Theme.fontMono
                font.pixelSize: 9
                elide: Text.ElideMiddle
                Layout.maximumWidth: 210
            }

            Item { Layout.fillWidth: true }

            RowLayout {
                spacing: 4
                ActionButton {
                    label: field3d.cloudScanActive ? "REC SCAN ●" : "SCAN"
                    active: field3d.cloudScanActive
                    buttonHeight: 24; fontSize: 9
                    onClicked: field3d.cloudScanActive = !field3d.cloudScanActive
                }
                ActionButton {
                    label: "SNAP"
                    buttonHeight: 24; fontSize: 9
                    onClicked: field3d.captureCloudSnapshot()
                }
                ActionButton {
                    label: "CLR"
                    visible: field3d.capturedCloudCount > 0
                    buttonHeight: 24; fontSize: 9
                    onClicked: field3d.clearCapturedCloud()
                }
                ActionButton {
                    label: "EXPORT .PLY"
                    buttonHeight: 24; fontSize: 9
                    onClicked: field3d.exportPointCloudPly()
                }
            }

            Rectangle { width: 1; height: 18; color: Theme.hairlineBorder }

            RowLayout {
                spacing: 6
                Text { text: "PT SIZE:"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 9 }
                StyledSlider {
                    Layout.preferredWidth: 74
                    from: 1.0
                    to: 5.0
                    value: field3d.pointSizePx
                    onMoved: field3d.pointSizePx = value
                }
                Text {
                    text: field3d.pointSizePx.toFixed(1) + "px"
                    color: Theme.textOnSurface
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                    Layout.preferredWidth: 32
                }
            }

            RowLayout {
                spacing: 6
                Text { text: "DENSITY:"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 9 }
                StyledSlider {
                    Layout.preferredWidth: 86
                    from: 20
                    to: 100
                    value: field3d.quiverDensity
                    onMoved: field3d.quiverDensity = value
                }
                Text {
                    text: Math.round(field3d.quiverDensity) + "%"
                    color: Theme.textOnSurface
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                    Layout.preferredWidth: 32
                }
            }
        }
    }
}
