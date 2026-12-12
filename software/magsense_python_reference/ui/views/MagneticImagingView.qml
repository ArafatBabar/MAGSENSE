import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MagSense.Charts 1.0
import "../theme"
import "../components"

ColumnLayout {
    id: root
    spacing: 0

    // =========================================================================
    // 1. SCIENTIFIC SUB-HEADER QUICK BAR (32 px)
    // =========================================================================
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 32
        color: Theme.surfaceContainerLow

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.hairlineBorder
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 14

            RowLayout {
                spacing: 8
                Rectangle {
                    width: 7
                    height: 7
                    radius: 4
                    color: Theme.primary
                }
                Text {
                    text: "2D MAGNETIC FIELD IMAGING"
                    color: Theme.primary
                    font.family: Theme.fontSans
                    font.pixelSize: 12
                    font.weight: Font.Bold
                    font.letterSpacing: 0.7
                }
                Rectangle {
                    height: 20
                    width: modelTxt.implicitWidth + 14
                    radius: Theme.radiusSm
                    color: Theme.surfaceContainer
                    border.width: 1
                    border.color: Theme.hairlineBorder
                    Text {
                        id: modelTxt
                        anchors.centerIn: parent
                        text: "Bicubic + Measured Fiducials"
                        color: Theme.primaryFixed
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                    }
                }
            }

            RowLayout {
                visible: root.width >= 1180
                spacing: 8
                Text { text: "Array:"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 11 }
                Text { text: "MMC5983MA (5 Ch)"; color: Theme.textOnSurface; font.family: Theme.fontMono; font.pixelSize: 11 }
                Text { text: "•"; color: Theme.outline }
                Text { text: "FOV:"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 11 }
                Text { text: "60 × 60 mm"; color: Theme.textOnSurface; font.family: Theme.fontMono; font.pixelSize: 11; font.weight: Font.DemiBold }
                Text { text: "•"; color: Theme.outline }
                Text { text: "Cross:"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 11 }
                Text { text: "40 mm Baseline"; color: Theme.textOnSurface; font.family: Theme.fontMono; font.pixelSize: 11 }
            }

            Item { Layout.fillWidth: true }

            RowLayout {
                spacing: 6
                Text { text: "Interpolation:"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 11 }
                Text { text: "Bicubic Spline"; color: Theme.primaryFixed; font.family: Theme.fontMono; font.pixelSize: 11 }
                Text { text: "|"; color: Theme.outline }
                Text { text: "Palette:"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 11 }
                Text {
                    text: imgPlot.paletteId === "iron" ? "Thermal Iron" : (imgPlot.paletteId === "cyan" ? "High-Contrast Cyan" : "Monochrome Steel")
                    color: Theme.textOnSurface
                    font.family: Theme.fontMono
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
            }
        }
    }

    // =========================================================================
    // 2. MAIN WORKSPACE: IMMERSIVE VIEWPORT + METROLOGY DOCK
    // =========================================================================
    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0

        // ---- Left: Immersive 2D Magnetic Field Viewport ----
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Theme.viewportBg
            clip: true

            HeatmapPlotItem {
                id: imgPlot
                anchors.fill: parent
                anchors.margins: 18
                controller: acqController
            }

            // Perimeter Coordinate Rulers (-30 mm .. +30 mm)
            RowLayout {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.topMargin: 4
                anchors.leftMargin: 56
                anchors.rightMargin: 56
                Repeater {
                    model: ["-30 mm", "-20", "-10", "X: 0.0", "+10", "+20", "+30 mm"]
                    delegate: Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: modelData
                        color: modelData === "X: 0.0" ? Theme.primaryFixed : Qt.rgba(Theme.outline.r, Theme.outline.g, Theme.outline.b, 0.55)
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        font.weight: modelData === "X: 0.0" ? Font.Bold : Font.Normal
                    }
                }
            }

            RowLayout {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottomMargin: 4
                anchors.leftMargin: 56
                anchors.rightMargin: 56
                Repeater {
                    model: ["-30 mm", "-20", "-10", "0.0", "+10", "+20", "+30 mm"]
                    delegate: Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: modelData
                        color: Qt.rgba(Theme.outline.r, Theme.outline.g, Theme.outline.b, 0.5)
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                    }
                }
            }

            ColumnLayout {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.leftMargin: 6
                anchors.topMargin: 44
                anchors.bottomMargin: 44
                Repeater {
                    model: ["+30", "+20", "+10", "0", "-10", "-20", "-30"]
                    delegate: Text {
                        Layout.fillHeight: true
                        verticalAlignment: Text.AlignVCenter
                        text: modelData
                        color: modelData === "0" ? Theme.primary : Qt.rgba(Theme.outline.r, Theme.outline.g, Theme.outline.b, 0.55)
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        font.weight: modelData === "0" ? Font.Bold : Font.Normal
                    }
                }
            }

            // Floating Top-Left Pill Toolbar (Tools + Layer Toggles)
            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.topMargin: 22
                anchors.leftMargin: 28
                height: 36
                width: pillRow.implicitWidth + 16
                radius: 18
                color: Qt.rgba(Theme.surfaceContainerHigh.r, Theme.surfaceContainerHigh.g, Theme.surfaceContainerHigh.b, 0.92)
                border.width: 1
                border.color: Theme.outlineVariant
                z: 20

                RowLayout {
                    id: pillRow
                    anchors.centerIn: parent
                    spacing: 4

                    // Tool 1: Point Probe
                    Rectangle {
                        height: 26
                        width: probeTxt.implicitWidth + 20
                        radius: 13
                        color: imgPlot.toolMode === "probe" ? Theme.secondaryContainer : "transparent"
                        Text {
                            id: probeTxt
                            anchors.centerIn: parent
                            text: "(+) Point Probe"
                            color: imgPlot.toolMode === "probe" ? Theme.textOnSecondaryContainer : Theme.textOnSurfaceVariant
                            font.family: Theme.fontSans
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: imgPlot.toolMode = "probe"
                        }
                    }

                    // Tool 2: Transect
                    Rectangle {
                        height: 26
                        width: tranTxt.implicitWidth + 20
                        radius: 13
                        color: imgPlot.toolMode === "transect" ? Theme.surfaceContainerHighest : "transparent"
                        border.width: imgPlot.toolMode === "transect" ? 1 : 0
                        border.color: Theme.tertiary
                        Text {
                            id: tranTxt
                            anchors.centerIn: parent
                            text: "/ Transect"
                            color: Theme.tertiary
                            font.family: Theme.fontSans
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: imgPlot.toolMode = "transect"
                        }
                    }

                    // Tool 3: Pan
                    Rectangle {
                        height: 26
                        width: 28
                        radius: 13
                        color: imgPlot.toolMode === "pan" ? Theme.secondaryContainer : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: "PAN"
                            color: imgPlot.toolMode === "pan" ? Theme.primary : Theme.textOnSurfaceVariant
                            font.family: Theme.fontMono
                            font.pixelSize: 9
                            font.weight: Font.Bold
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: imgPlot.toolMode = "pan"
                        }
                    }

                    // Reset View
                    Rectangle {
                        height: 26
                        width: 28
                        radius: 13
                        color: resetMouse.containsMouse ? Theme.surfaceBright : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: "FIT"
                            color: Theme.textOnSurfaceVariant
                            font.family: Theme.fontMono
                            font.pixelSize: 9
                            font.weight: Font.Bold
                        }
                        MouseArea {
                            id: resetMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: imgPlot.resetView()
                        }
                    }

                    Rectangle { width: 1; height: 16; color: Theme.outlineVariant }

                    // Layer Toggles
                    Repeater {
                        model: [
                            { key: "contours", label: "CONTOURS" },
                            { key: "vectors",  label: "FLUX VECTORS" },
                            { key: "sensors",  label: "SENSORS" },
                            { key: "grid",     label: "GRID" }
                        ]
                        delegate: Rectangle {
                            property bool isOn: {
                                if (modelData.key === "contours") return imgPlot.showContours
                                if (modelData.key === "vectors")  return imgPlot.showVectors
                                if (modelData.key === "sensors")  return imgPlot.showSensors
                                return imgPlot.showGrid
                            }
                            height: 24
                            width: togTxt.implicitWidth + 16
                            radius: 12
                            color: isOn ? Theme.surfaceContainerHighest : "transparent"
                            Text {
                                id: togTxt
                                anchors.centerIn: parent
                                text: modelData.label + (modelData.key === "contours" ? (isOn ? " ON" : " OFF") : "")
                                color: isOn ? Theme.primaryFixed : Theme.outline
                                font.family: Theme.fontSans
                                font.pixelSize: 9
                                font.weight: Font.Bold
                                font.letterSpacing: 0.4
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (modelData.key === "contours") imgPlot.showContours = !imgPlot.showContours
                                    else if (modelData.key === "vectors") imgPlot.showVectors = !imgPlot.showVectors
                                    else if (modelData.key === "sensors") imgPlot.showSensors = !imgPlot.showSensors
                                    else imgPlot.showGrid = !imgPlot.showGrid
                                }
                            }
                        }
                    }

                    Rectangle { width: 1; height: 16; color: Theme.outlineVariant }

                    // Vector Component Switcher
                    Rectangle {
                        height: 24
                        width: compTxt.implicitWidth + 14
                        radius: 12
                        color: Theme.surfaceContainerLowest
                        border.width: 1
                        border.color: Theme.hairlineBorder
                        Text {
                            id: compTxt
                            anchors.centerIn: parent
                            text: imgPlot.componentMode === "mag" ? "|B|" : ("B" + imgPlot.componentMode)
                            color: Theme.primary
                            font.family: Theme.fontMono
                            font.pixelSize: 10
                            font.weight: Font.Bold
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                var m = ["mag", "z", "x", "y"]
                                imgPlot.componentMode = m[(m.indexOf(imgPlot.componentMode) + 1) % m.length]
                            }
                        }
                    }
                }
            }

            // Floating Bottom-Left Resolution & Measurement Distinction HUD
            Rectangle {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.leftMargin: 28
                anchors.bottomMargin: 24
                height: 26
                width: hudRow.implicitWidth + 18
                radius: Theme.radiusLg
                color: Qt.rgba(Theme.surfaceContainerHigh.r, Theme.surfaceContainerHigh.g, Theme.surfaceContainerHigh.b, 0.90)
                border.width: 1
                border.color: Theme.hairlineBorder
                z: 20

                RowLayout {
                    id: hudRow
                    anchors.centerIn: parent
                    spacing: 8
                    Rectangle { width: 6; height: 6; radius: 3; color: Theme.primary }
                    Text {
                        text: "Res: 6.25 nT/LSB"
                        color: Theme.primaryFixed
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                    }
                    Text { text: "/"; color: Theme.outline; font.pixelSize: 10 }
                    Text {
                        text: "Fiducials (+): Measured"
                        color: Theme.primary
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                    }
                    Text { text: "/"; color: Theme.outline; font.pixelSize: 10 }
                    Text {
                        text: "Hull: Interp | Outer: Extrap"
                        color: Theme.textOnSurfaceVariant
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                    }
                }
            }
        }

        // ---- Right: Precision Inspection & Metrology Dock ----
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: Math.min(390, Math.max(330, root.width * 0.27))
            color: Theme.surfaceContainerLow

            Rectangle {
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                width: 1
                color: Theme.hairlineBorder
            }

            RowLayout {
                anchors.fill: parent
                spacing: 0

                // Vertical Calibrated LUT Scale Bar (78 px)
                VerticalLutBar {
                    Layout.fillHeight: true
                    minVal: imgPlot.lutMin
                    maxVal: imgPlot.lutMax
                    probeVal: imgPlot.probeValueUt
                    autoSpan: imgPlot.autoScale
                    paletteId: imgPlot.paletteId
                    onToggleAutoSpan: imgPlot.autoScale = !imgPlot.autoScale
                }

                // Inspection Cards Column
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 0

                    // Metrology Dock Header
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 38
                        color: Theme.surfaceContainerHigh

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 1
                            color: Theme.hairlineBorder
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            Text {
                                text: "METROLOGY DOCK"
                                color: Theme.textOnSurface
                                font.family: Theme.fontSans
                                font.pixelSize: 12
                                font.weight: Font.Bold
                                font.letterSpacing: 0.6
                                Layout.fillWidth: true
                            }
                            Rectangle {
                                width: 54
                                height: 20
                                radius: Theme.radiusSm
                                color: Theme.surfaceContainerLowest
                                border.width: 1
                                border.color: Theme.hairlineBorder
                                Text {
                                    anchors.centerIn: parent
                                    text: dashboardVM.streaming ? "ONLINE" : "HOLD"
                                    color: dashboardVM.streaming ? Theme.primary : Theme.tertiary
                                    font.family: Theme.fontMono
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                }
                            }
                        }
                    }

                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentWidth: availableWidth
                        clip: true

                        ColumnLayout {
                            width: parent.width
                            spacing: 10

                            Item { height: 2 }

                            // Card 1: Point Probe (P1)
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.leftMargin: 10
                                Layout.rightMargin: 10
                                implicitHeight: probeCol.implicitHeight + 20
                                radius: Theme.radiusLg
                                color: Theme.surfaceContainer
                                border.width: 1
                                border.color: Theme.hairlineBorder

                                ColumnLayout {
                                    id: probeCol
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 8

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text {
                                            text: "POINT PROBE (P1)"
                                            color: Theme.outline
                                            font.family: Theme.fontSans
                                            font.pixelSize: 10
                                            font.weight: Font.Bold
                                            font.letterSpacing: 0.6
                                            Layout.fillWidth: true
                                        }
                                        Rectangle {
                                            width: srcTag.implicitWidth + 10
                                            height: 16
                                            radius: Theme.radiusSm
                                            color: Theme.surfaceContainerLowest
                                            border.width: 1
                                            border.color: imgPlot.probeProvenance === "DIRECT"
                                                          ? Theme.primary
                                                          : (imgPlot.probeProvenance === "EXTRAPOLATED" ? Theme.tertiary : Theme.outlineVariant)
                                            Text {
                                                id: srcTag
                                                anchors.centerIn: parent
                                                text: imgPlot.probeProvenance === "DIRECT"
                                                      ? "DIRECT SENSOR"
                                                      : (imgPlot.probeProvenance === "EXTRAPOLATED" ? "EXTRAPOLATED" : "INTERP (HULL)")
                                                color: imgPlot.probeProvenance === "DIRECT"
                                                       ? Theme.primary
                                                       : (imgPlot.probeProvenance === "EXTRAPOLATED" ? Theme.tertiary : Theme.secondary)
                                                font.family: Theme.fontMono
                                                font.pixelSize: 8
                                                font.weight: Font.Bold
                                            }
                                        }
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        height: 58
                                        radius: Theme.radiusControl
                                        color: Theme.surfaceContainerLowest
                                        border.width: 1
                                        border.color: Theme.hairlineBorder

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: 8
                                            spacing: 2
                                            Text {
                                                text: "B-FIELD (" + (imgPlot.componentMode === "mag" ? "|B| TOTAL" : ("B" + imgPlot.componentMode.toUpperCase())) + ")"
                                                color: Theme.outline
                                                font.family: Theme.fontMono
                                                font.pixelSize: 9
                                            }
                                            RowLayout {
                                                spacing: 6
                                                Text {
                                                    text: (imgPlot.probeValueUt >= 0 ? "+" : "") + imgPlot.probeValueUt.toFixed(2)
                                                    color: Theme.primary
                                                    font.family: Theme.fontMono
                                                    font.pixelSize: 24
                                                    font.weight: Font.Bold
                                                }
                                                Text {
                                                    text: "µT"
                                                    color: Theme.textOnSurfaceVariant
                                                    font.family: Theme.fontSans
                                                    font.pixelSize: 12
                                                    Layout.alignment: Qt.AlignBaseline
                                                }
                                                Item { Layout.fillWidth: true }
                                                Text {
                                                    text: "±" + imgPlot.probeUncertaintyUt.toFixed(2) + " µT (" + imgPlot.probeConfidencePct.toFixed(0) + "%)"
                                                    color: imgPlot.probeProvenance === "EXTRAPOLATED" ? Theme.tertiary : Theme.textOnSurfaceVariant
                                                    font.family: Theme.fontMono
                                                    font.pixelSize: 9
                                                    Layout.alignment: Qt.AlignBaseline
                                                }
                                            }
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Rectangle {
                                            Layout.fillWidth: true
                                            height: 46
                                            radius: Theme.radiusControl
                                            color: Theme.surfaceContainerLowest
                                            border.width: 1
                                            border.color: Theme.hairlineBorder
                                            ColumnLayout {
                                                anchors.fill: parent
                                                anchors.margins: 7
                                                spacing: 2
                                                Text { text: "COORDINATES"; color: Theme.outline; font.pixelSize: 9; font.family: Theme.fontMono }
                                                Text {
                                                    text: imgPlot.probeXmm.toFixed(1) + ", " + imgPlot.probeYmm.toFixed(1) + " mm"
                                                    color: Theme.textOnSurface
                                                    font.family: Theme.fontMono
                                                    font.pixelSize: 12
                                                    font.weight: Font.DemiBold
                                                }
                                            }
                                        }

                                        Rectangle {
                                            Layout.fillWidth: true
                                            height: 46
                                            radius: Theme.radiusControl
                                            color: Theme.surfaceContainerLowest
                                            border.width: 1
                                            border.color: Theme.hairlineBorder
                                            ColumnLayout {
                                                anchors.fill: parent
                                                anchors.margins: 7
                                                spacing: 2
                                                Text { text: "GRADIENT |∇B|"; color: Theme.outline; font.pixelSize: 9; font.family: Theme.fontMono }
                                                Text {
                                                    text: imgPlot.probeGradUtMm.toFixed(2) + " µT/mm"
                                                    color: Theme.textOnSurface
                                                    font.family: Theme.fontMono
                                                    font.pixelSize: 12
                                                    font.weight: Font.DemiBold
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // Card 2: Transect Slice (A -> B)
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.leftMargin: 10
                                Layout.rightMargin: 10
                                implicitHeight: tranCol.implicitHeight + 20
                                radius: Theme.radiusLg
                                color: Theme.surfaceContainer
                                border.width: 1
                                border.color: Theme.hairlineBorder

                                ColumnLayout {
                                    id: tranCol
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 8

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Rectangle { width: 7; height: 7; radius: 4; color: Theme.tertiary }
                                        Text {
                                            text: "TRANSECT SLICE (A→B)"
                                            color: Theme.textOnSurface
                                            font.family: Theme.fontSans
                                            font.pixelSize: 10
                                            font.weight: Font.Bold
                                            font.letterSpacing: 0.6
                                            Layout.fillWidth: true
                                        }
                                        Text {
                                            text: "Length " + imgPlot.transectLengthMm.toFixed(1) + " mm"
                                            color: Theme.outline
                                            font.family: Theme.fontMono
                                            font.pixelSize: 10
                                        }
                                    }

                                    TransectChart {
                                        Layout.fillWidth: true
                                        values: imgPlot.transectValues
                                        peakVal: imgPlot.transectPeakUt
                                        fwhmMm: imgPlot.transectFwhmMm
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text {
                                            text: "Pt A (" + imgPlot.transectAxMm.toFixed(1) + ", " + imgPlot.transectAyMm.toFixed(1) + ")"
                                            color: Theme.outline
                                            font.family: Theme.fontMono
                                            font.pixelSize: 9
                                            Layout.fillWidth: true
                                        }
                                        Text {
                                            text: "Pt B (" + imgPlot.transectBxMm.toFixed(1) + ", " + imgPlot.transectByMm.toFixed(1) + ")"
                                            color: Theme.outline
                                            font.family: Theme.fontMono
                                            font.pixelSize: 9
                                        }
                                    }
                                }
                            }

                            // Card 3: Scene Metrology
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.leftMargin: 10
                                Layout.rightMargin: 10
                                implicitHeight: sceneCol.implicitHeight + 20
                                radius: Theme.radiusLg
                                color: Theme.surfaceContainer
                                border.width: 1
                                border.color: Theme.hairlineBorder

                                ColumnLayout {
                                    id: sceneCol
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 6

                                    Text {
                                        text: "SCENE METROLOGY"
                                        color: Theme.outline
                                        font.family: Theme.fontSans
                                        font.pixelSize: 10
                                        font.weight: Font.Bold
                                        font.letterSpacing: 0.6
                                    }

                                    Repeater {
                                        model: [
                                            { lbl: "Peak Magnetic Flux:",     val: (imgPlot.scenePeakUt >= 0 ? "+" : "") + imgPlot.scenePeakUt.toFixed(2) + " µT", col: Theme.error },
                                            { lbl: "Minimum Magnetic Flux:",  val: (imgPlot.sceneMinUt >= 0 ? "+" : "") + imgPlot.sceneMinUt.toFixed(2) + " µT",   col: Theme.secondary },
                                            { lbl: "Array Gradient |∇B|:",    val: imgPlot.sceneMaxGradUtMm.toFixed(3) + " µT/mm", col: Theme.textOnSurface },
                                            { lbl: "Sensor Spread (Max-Min):", val: imgPlot.sensorSpreadUt.toFixed(2) + " µT",    col: Theme.primaryFixed }
                                        ]
                                        delegate: Rectangle {
                                            Layout.fillWidth: true
                                            height: 28
                                            radius: Theme.radiusSm
                                            color: Theme.surfaceContainerLowest
                                            border.width: 1
                                            border.color: Theme.hairlineBorder
                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 8
                                                anchors.rightMargin: 8
                                                Text {
                                                    text: modelData.lbl
                                                    color: Theme.textOnSurfaceVariant
                                                    font.family: Theme.fontMono
                                                    font.pixelSize: 10
                                                    Layout.fillWidth: true
                                                }
                                                Text {
                                                    text: modelData.val
                                                    color: modelData.col
                                                    font.family: Theme.fontMono
                                                    font.pixelSize: 12
                                                    font.weight: Font.Bold
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // Card 4: Color Map Selector
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.leftMargin: 10
                                Layout.rightMargin: 10
                                implicitHeight: cmapCol.implicitHeight + 20
                                radius: Theme.radiusLg
                                color: Theme.surfaceContainer
                                border.width: 1
                                border.color: Theme.hairlineBorder

                                ColumnLayout {
                                    id: cmapCol
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 6

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text {
                                            text: "COLOR MAP"
                                            color: Theme.outline
                                            font.family: Theme.fontSans
                                            font.pixelSize: 10
                                            font.weight: Font.Bold
                                            font.letterSpacing: 0.6
                                            Layout.fillWidth: true
                                        }
                                        Text {
                                            text: "Radiance"
                                            color: Theme.primary
                                            font.family: Theme.fontMono
                                            font.pixelSize: 10
                                            font.weight: Font.DemiBold
                                        }
                                    }

                                    Repeater {
                                        model: [
                                            { id: "steel", name: "Monochrome Steel",   c0: "#07090d", c1: "#9ecaff", c2: "#ffffff" },
                                            { id: "iron",  name: "Thermal Iron",       c0: "#104b6b", c1: "#feb960", c2: "#ffb4ab" },
                                            { id: "cyan",  name: "High-Contrast Cyan", c0: "#001d36", c1: "#00e5ff", c2: "#ffffff" }
                                        ]
                                        delegate: Rectangle {
                                            property bool isSel: imgPlot.paletteId === modelData.id
                                            Layout.fillWidth: true
                                            height: 30
                                            radius: Theme.radiusControl
                                            color: isSel ? Theme.surfaceContainerHighest : Theme.surfaceContainerLowest
                                            border.width: 1
                                            border.color: isSel ? Qt.rgba(Theme.primary.r, Theme.primary.g, Theme.primary.b, 0.45) : Theme.hairlineBorder

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 10
                                                anchors.rightMargin: 10
                                                spacing: 8

                                                Rectangle {
                                                    width: 12
                                                    height: 12
                                                    radius: 6
                                                    gradient: Gradient {
                                                        orientation: Gradient.Horizontal
                                                        GradientStop { position: 0.0; color: modelData.c0 }
                                                        GradientStop { position: 0.5; color: modelData.c1 }
                                                        GradientStop { position: 1.0; color: modelData.c2 }
                                                    }
                                                }

                                                Text {
                                                    text: modelData.name
                                                    color: isSel ? Theme.textOnSurface : Theme.textOnSurfaceVariant
                                                    font.family: Theme.fontSans
                                                    font.pixelSize: 11
                                                    font.weight: isSel ? Font.DemiBold : Font.Normal
                                                    Layout.fillWidth: true
                                                }

                                                Canvas {
                                                    visible: isSel
                                                    width: 12
                                                    height: 12
                                                    onPaint: {
                                                        var ctx = getContext("2d")
                                                        ctx.clearRect(0, 0, width, height)
                                                        ctx.strokeStyle = Theme.primary
                                                        ctx.lineWidth = 1.8
                                                        ctx.beginPath()
                                                        ctx.moveTo(2, 6.5)
                                                        ctx.lineTo(5, 9.5)
                                                        ctx.lineTo(10, 3)
                                                        ctx.stroke()
                                                    }
                                                }
                                            }

                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: imgPlot.paletteId = modelData.id
                                            }
                                        }
                                    }
                                }
                            }

                            Item { height: 6 }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // 3. INTEGRATED TIME SCRUB & DAQ PLAYBACK BAR (54 px)
    // =========================================================================
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 54
        color: Theme.surfaceContainer

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 1
            color: Theme.hairlineBorder
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 12

            // Left: LIVE SYNC + Transport Cluster + Speed
            RowLayout {
                spacing: 6

                Rectangle {
                    height: 28
                    width: syncRow.implicitWidth + 18
                    radius: Theme.radiusControl
                    color: Theme.surfaceContainerLowest
                    border.width: 1
                    border.color: dashboardVM.liveSync ? Qt.rgba(Theme.primary.r, Theme.primary.g, Theme.primary.b, 0.45) : Theme.outlineVariant

                    RowLayout {
                        id: syncRow
                        anchors.centerIn: parent
                        spacing: 6
                        Rectangle {
                            width: 7
                            height: 7
                            radius: 4
                            color: dashboardVM.liveSync ? Theme.primary : Theme.tertiary
                        }
                        Text {
                            text: dashboardVM.liveSync ? "LIVE SYNC" : "SCRUB HOLD"
                            color: dashboardVM.liveSync ? Theme.primary : Theme.tertiary
                            font.family: Theme.fontSans
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            font.letterSpacing: 0.5
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: dashboardVM.returnToLiveSync()
                    }
                }

                Rectangle { width: 1; height: 22; color: Theme.hairlineBorder }

                Rectangle {
                    height: 30
                    width: transRow.implicitWidth + 8
                    radius: Theme.radiusControl
                    color: Theme.surfaceContainerLow
                    border.width: 1
                    border.color: Theme.hairlineBorder

                    RowLayout {
                        id: transRow
                        anchors.centerIn: parent
                        spacing: 3

                        ActionButton { label: "|<"; buttonHeight: 24; onClicked: dashboardVM.scrubTo(0) }
                        ActionButton { label: "<<"; buttonHeight: 24; onClicked: dashboardVM.stepFrame(-25) }
                        ActionButton {
                            label: dashboardVM.streaming ? "||" : ">"
                            primary: true
                            buttonHeight: 24
                            onClicked: dashboardVM.toggleStreaming()
                        }
                        ActionButton { label: ">>"; buttonHeight: 24; onClicked: dashboardVM.stepFrame(25) }
                        ActionButton { label: ">|"; buttonHeight: 24; onClicked: dashboardVM.returnToLiveSync() }
                    }
                }

                Rectangle {
                    height: 26
                    width: spdTxt.implicitWidth + 16
                    radius: Theme.radiusControl
                    color: Theme.surfaceContainerLow
                    border.width: 1
                    border.color: Theme.hairlineBorder
                    Text {
                        id: spdTxt
                        anchors.centerIn: parent
                        text: "Rate: " + dashboardVM.sampleRateHz + " Hz"
                        color: Theme.primary
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        font.weight: Font.Bold
                    }
                }
            }

            // Center: Frame Scrubber Track
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: "FRAME #" + dashboardVM.scrubIndex + " / " + dashboardVM.bufferCount + " (Cap " + dashboardVM.bufferCapacity + ")"
                        color: Theme.primary
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        Layout.fillWidth: true
                    }
                    Text {
                        text: "TIME: " + dashboardVM.displayTimeText + "  |  RATE: " + dashboardVM.measuredHz.toFixed(1) + " Hz"
                        color: Theme.textOnSurfaceVariant
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                    }
                }

                StyledSlider {
                    Layout.fillWidth: true
                    from: 0
                    to: Math.max(1, dashboardVM.bufferCount - 1)
                    value: dashboardVM.scrubIndex
                    onMoved: dashboardVM.scrubTo(Math.round(value))
                }
            }

            // Right: Export CSV & Save Frame
            RowLayout {
                spacing: 8
                ActionButton {
                    label: "EXPORT CSV"
                    buttonHeight: 30
                    onClicked: dashboardVM.exportFrameSnapshot()
                }
                ActionButton {
                    label: "SAVE FRAME"
                    primary: true
                    buttonHeight: 30
                    onClicked: dashboardVM.exportFrameSnapshot()
                }
            }
        }
    }
}
