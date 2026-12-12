import QtQuick
import QtQuick.Layouts
import MagSense.Charts 1.0
import "../theme"
import "../components"

ColumnLayout {
    id: root
    spacing: 0

    // Shared Scope Control State (syncs main single/overlay canvas + 3-pane 5x XYZ mode)
    property string scopeLayout: "overlay"   // 'overlay' | 'xyz_sync' | 'single_xyz'
    property string axisComp: "mag"          // 'mag' | 'x' | 'y' | 'z'
    property real windowSec: 6.0
    property int chMask: 31                  // bitmask S0..S4
    property string coupling: "dc"           // 'dc' | 'ac'
    property bool lpfOn: false
    property string trigMode: "auto"         // 'auto' | 'norm' | 'single'
    property int trigCh: 0
    property string trigEdge: "rising"
    property bool cursorsOn: true
    property int focusSensor: 0
    readonly property var activeScope: scopeLayout === "xyz_sync" ? scopeZ : mainScope

    function syncAllScopes() {
        var scopes = [mainScope, scopeX, scopeY, scopeZ]
        for (var i = 0; i < scopes.length; i++) {
            var sc = scopes[i]
            sc.windowSeconds = root.windowSec
            sc.couplingMode = root.coupling
            sc.lpfEnabled = root.lpfOn
            sc.triggerMode = root.trigMode
            sc.triggerChannel = root.trigCh
            sc.triggerEdge = root.trigEdge
            sc.cursorsEnabled = root.cursorsOn
            for (var c = 0; c < 5; c++) {
                sc.setChannelEnabled(c, ((root.chMask >> c) & 1) === 1)
            }
        }
        mainScope.displayMode = (root.scopeLayout === "single_xyz") ? "xyz" : "array_mag"
        mainScope.axisComponent = root.axisComp
        mainScope.sensorIndex = root.focusSensor
    }

    function toggleCh(idx) {
        root.chMask = root.chMask ^ (1 << idx)
        if (root.chMask === 0) root.chMask = (1 << idx) // keep at least 1 active
        root.focusSensor = idx
        syncAllScopes()
    }

    // =========================================================================
    // 1. Chronos-DAQ Top Oscilloscope Control Banner (40 px)
    // =========================================================================
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 40
        color: Theme.surfaceContainerLow
        border.width: 1
        border.color: Theme.hairlineBorder

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 10

            // Running / Single Status Badge
            Rectangle {
                height: 22
                width: runRow.implicitWidth + 14
                radius: Theme.radiusControl
                color: "#0F291E"
                border.width: 1
                border.color: "#1B5E3F"

                RowLayout {
                    id: runRow
                    anchors.centerIn: parent
                    spacing: 5
                    Rectangle {
                        width: 6; height: 6; radius: 3
                        color: mainScope.singleFrozen ? Theme.tertiary : "#34D399"
                    }
                    Text {
                        text: mainScope.singleFrozen ? "HOLD (TRIG)" : (dashboardVM.streaming ? "RUNNING" : "PAUSED")
                        color: mainScope.singleFrozen ? Theme.tertiary : "#34D399"
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        font.weight: Font.Bold
                    }
                }
            }

            Text {
                text: "CHRONOS-DAQ HIGH-SPEED SCOPE"
                color: Theme.textOnSurface
                font.family: Theme.fontSans
                font.pixelSize: 12
                font.weight: Font.Bold
                font.letterSpacing: 0.5
            }

            Rectangle { width: 1; height: 14; color: Theme.hairlineBorder }

            Text {
                visible: root.width >= 1150
                text: dashboardVM.sampleRateHz + " Hz • 18-bit Σ-Δ"
                color: Theme.textOnSurfaceVariant
                font.family: Theme.fontMono
                font.pixelSize: 10
            }
            Text { text: "/"; color: Theme.outline; visible: root.width >= 1150; font.pixelSize: 10 }
            Text {
                text: "WINDOW: " + root.windowSec.toFixed(1) + "s (" + (root.windowSec * 100.0).toFixed(0) + " ms/div)"
                color: Theme.primaryFixed
                font.family: Theme.fontMono
                font.pixelSize: 10
            }
            Text { text: "/"; color: Theme.outline; visible: root.width >= 1240; font.pixelSize: 10 }
            Text {
                visible: root.width >= 1240
                text: "NOISE FLOOR: " + root.activeScope.noiseFloorUtRtHz.toFixed(3) + " µT/√Hz"
                color: Theme.textOnSurfaceVariant
                font.family: Theme.fontMono
                font.pixelSize: 10
            }

            Item { Layout.fillWidth: true }

            // Trigger Quick Status
            Rectangle {
                height: 24
                width: trigQuick.implicitWidth + 14
                radius: Theme.radiusControl
                color: Theme.surfaceContainerLowest
                border.width: 1
                border.color: Theme.hairlineBorder

                RowLayout {
                    id: trigQuick
                    anchors.centerIn: parent
                    spacing: 6
                    Text { text: "TRIG"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 9 }
                    Text {
                        text: root.trigMode.toUpperCase() + " [" + (root.trigEdge === "rising" ? "↗" : "↘") + "]"
                        color: Theme.tertiary
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        font.weight: Font.Bold
                    }
                    Text {
                        text: "CH" + (root.trigCh + 1) + " (S" + root.trigCh + ")"
                        color: Theme.primary
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                    }
                }
            }

            ActionButton {
                label: "ARM SINGLE"
                active: root.trigMode === "single" && mainScope.singleArmed
                buttonHeight: 24
                fontSize: 10
                onClicked: {
                    root.trigMode = "single"
                    mainScope.armSingle()
                    scopeX.armSingle()
                    scopeY.armSingle()
                    scopeZ.armSingle()
                }
            }

            ActionButton {
                label: "AUTO-SCALE"
                primary: true
                buttonHeight: 24
                fontSize: 10
                onClicked: {
                    mainScope.resetView()
                    scopeX.resetView()
                    scopeY.resetView()
                    scopeZ.resetView()
                }
            }
        }
    }

    // =========================================================================
    // 2. Main Split Body (Oscilloscope Stage + Bottom Deck | Right Sidebar)
    // =========================================================================
    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0

        // ---------------------------------------------------------------------
        // LEFT: Oscilloscope Canvas + Top Trace/Cursor Strip + Bottom Deck
        // ---------------------------------------------------------------------
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Top Channel Legend + Layout Switcher + Cursor Readout Plaque
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                color: Theme.surfaceContainer
                border.width: 1
                border.color: Theme.hairlineBorder

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8

                    // Mode Switcher: 5-CH OVERLAY | 5-CH XYZ SYNC | 1-CH XYZ
                    RowLayout {
                        spacing: 3
                        Repeater {
                            model: [
                                { id: "overlay",    lbl: "5-CH OVERLAY" },
                                { id: "xyz_sync",   lbl: "5-CH XYZ SYNC" },
                                { id: "single_xyz", lbl: "1-CH S" + root.focusSensor + " XYZ" }
                            ]
                            delegate: ActionButton {
                                label: modelData.lbl
                                active: root.scopeLayout === modelData.id
                                buttonHeight: 24
                                fontSize: 9
                                onClicked: {
                                    root.scopeLayout = modelData.id
                                    syncAllScopes()
                                }
                            }
                        }
                    }

                    Rectangle { width: 1; height: 18; color: Theme.hairlineBorder }

                    // Active axis readout tag + Provenance indicator
                    Text {
                        text: (root.scopeLayout === "xyz_sync"
                               ? "SYNC: ALL 5 SENSORS × [Bx, By, Bz]"
                               : (root.scopeLayout === "single_xyz"
                                  ? "SENSOR S" + root.focusSensor + ": Bx / By / Bz / |B|"
                                  : "5-CH AXIS: " + (root.axisComp === "mag" ? "|B| TOTAL" : "B" + root.axisComp.toUpperCase()))) +
                              "  •  PROVENANCE: " + ((root.coupling === "ac" || root.lpfOn) ? "DIRECT (CONDITIONED)" : "DIRECT")
                        color: Theme.primaryFixed
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        Layout.fillWidth: true
                    }

                    // Dual Cursor Telemetry Plaque (Amber highlight, matching Stitch)
                    Rectangle {
                        height: 28
                        width: curReadout.implicitWidth + 28
                        radius: Theme.radiusControl
                        color: Theme.surfaceContainerLowest
                        border.width: 1
                        border.color: Qt.rgba(Theme.tertiary.r, Theme.tertiary.g, Theme.tertiary.b, 0.55)

                        RowLayout {
                            id: curReadout
                            anchors.centerIn: parent
                            spacing: 12

                            RowLayout {
                                spacing: 4
                                Text { text: "ΔX:"; color: Theme.tertiary; font.family: Theme.fontMono; font.pixelSize: 9; font.weight: Font.Bold }
                                Text {
                                    text: root.activeScope.cursorDeltaMs.toFixed(1) + " ms"
                                    color: Theme.textOnSurface
                                    font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.Bold
                                }
                            }
                            RowLayout {
                                spacing: 4
                                Text { text: "1/ΔX:"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 9 }
                                Text {
                                    text: root.activeScope.cursorFreqHz.toFixed(2) + " Hz"
                                    color: Theme.primaryFixed
                                    font.family: Theme.fontMono; font.pixelSize: 10
                                }
                            }
                            RowLayout {
                                spacing: 4
                                Text { text: "ΔY:"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 9 }
                                Text {
                                    text: (root.activeScope.cursorDeltaYUt >= 0 ? "+" : "") + root.activeScope.cursorDeltaYUt.toFixed(2) + " µT"
                                    color: Theme.primary
                                    font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.Bold
                                }
                            }
                        }
                    }
                }
            }

            // Oscilloscope Viewport Area
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#07090d"
                clip: true

                // Mode A & C: Full single large PyQtGraph oscilloscope canvas
                WaveformPlotItem {
                    id: mainScope
                    anchors.fill: parent
                    anchors.margins: 4
                    visible: root.scopeLayout !== "xyz_sync"
                    controller: acqController
                    displayMode: root.scopeLayout === "single_xyz" ? "xyz" : "array_mag"
                    axisComponent: root.axisComp
                    sensorIndex: root.focusSensor
                    windowSeconds: root.windowSec
                    cursorsEnabled: root.cursorsOn
                }

                // Mode B: Synchronized 3-pane X / Y / Z oscilloscope across all 5 sensors
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 4
                    spacing: 4
                    visible: root.scopeLayout === "xyz_sync"

                    Repeater {
                        model: 0 // Explicit items below for direct ID sync
                    }

                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        color: "#07090d"; border.width: 1; border.color: Theme.hairlineBorder
                        WaveformPlotItem {
                            id: scopeX
                            anchors.fill: parent
                            visible: root.scopeLayout === "xyz_sync"
                            controller: acqController
                            displayMode: "array_mag"
                            axisComponent: "x"
                            windowSeconds: root.windowSec
                            cursorsEnabled: root.cursorsOn
                            showLegend: false
                        }
                        Rectangle {
                            anchors.left: parent.left; anchors.top: parent.top; anchors.leftMargin: 56; anchors.topMargin: 8
                            height: 18; width: paneLbl_Bx.implicitWidth + 10
                            radius: Theme.radiusSm
                            color: Qt.rgba(Theme.surfaceContainerLow.r, Theme.surfaceContainerLow.g, Theme.surfaceContainerLow.b, 0.88)
                            border.width: 1; border.color: Theme.hairlineBorder
                            Text {
                                id: paneLbl_Bx
                                anchors.centerIn: parent
                                text: "Bx PLANAR X (5 SENSORS)"
                                color: Theme.primary; font.family: Theme.fontMono; font.pixelSize: 9; font.weight: Font.Bold
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        color: "#07090d"; border.width: 1; border.color: Theme.hairlineBorder
                        WaveformPlotItem {
                            id: scopeY
                            anchors.fill: parent
                            visible: root.scopeLayout === "xyz_sync"
                            controller: acqController
                            displayMode: "array_mag"
                            axisComponent: "y"
                            windowSeconds: root.windowSec
                            cursorsEnabled: root.cursorsOn
                            showLegend: false
                        }
                        Rectangle {
                            anchors.left: parent.left; anchors.top: parent.top; anchors.leftMargin: 56; anchors.topMargin: 8
                            height: 18; width: paneLbl_By.implicitWidth + 10
                            radius: Theme.radiusSm
                            color: Qt.rgba(Theme.surfaceContainerLow.r, Theme.surfaceContainerLow.g, Theme.surfaceContainerLow.b, 0.88)
                            border.width: 1; border.color: Theme.hairlineBorder
                            Text {
                                id: paneLbl_By
                                anchors.centerIn: parent
                                text: "By PLANAR Y (5 SENSORS)"
                                color: Theme.secondary; font.family: Theme.fontMono; font.pixelSize: 9; font.weight: Font.Bold
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        color: "#07090d"; border.width: 1; border.color: Theme.hairlineBorder
                        WaveformPlotItem {
                            id: scopeZ
                            anchors.fill: parent
                            visible: root.scopeLayout === "xyz_sync"
                            controller: acqController
                            displayMode: "array_mag"
                            axisComponent: "z"
                            windowSeconds: root.windowSec
                            cursorsEnabled: root.cursorsOn
                            showLegend: false
                        }
                        Rectangle {
                            anchors.left: parent.left; anchors.top: parent.top; anchors.leftMargin: 56; anchors.topMargin: 8
                            height: 18; width: paneLbl_Bz.implicitWidth + 10
                            radius: Theme.radiusSm
                            color: Qt.rgba(Theme.surfaceContainerLow.r, Theme.surfaceContainerLow.g, Theme.surfaceContainerLow.b, 0.88)
                            border.width: 1; border.color: Theme.hairlineBorder
                            Text {
                                id: paneLbl_Bz
                                anchors.centerIn: parent
                                text: "Bz NORMAL Z (5 SENSORS)"
                                color: Theme.tertiary; font.family: Theme.fontMono; font.pixelSize: 9; font.weight: Font.Bold
                            }
                        }
                    }
                }

                // Bottom-Right Subtle Time Span Badge (clear of top cA/cB cursor flags)
                Rectangle {
                    visible: root.scopeLayout !== "xyz_sync"
                    anchors.right: parent.right
                    anchors.rightMargin: 14
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 32
                    height: 22
                    width: spanTxt.implicitWidth + 14
                    radius: Theme.radiusControl
                    color: Qt.rgba(Theme.surfaceContainerLow.r, Theme.surfaceContainerLow.g, Theme.surfaceContainerLow.b, 0.86)
                    border.width: 1
                    border.color: Theme.hairlineBorder
                    z: 20

                    Text {
                        id: spanTxt
                        anchors.centerIn: parent
                        text: "Center: " + root.activeScope.windowCenterS.toFixed(2) + " s • Span: " + root.windowSec.toFixed(2) + " s"
                        color: Theme.textOnSurfaceVariant
                        font.family: Theme.fontMono
                        font.pixelSize: 9
                    }
                }

                // Bottom-Left Cursor / Conditioning Pill
                Rectangle {
                    anchors.left: parent.left
                    anchors.leftMargin: 56
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 32
                    height: 22
                    width: condRow.implicitWidth + 14
                    radius: Theme.radiusControl
                    color: Qt.rgba(Theme.surfaceContainerHigh.r, Theme.surfaceContainerHigh.g, Theme.surfaceContainerHigh.b, 0.88)
                    border.width: 1
                    border.color: Theme.hairlineBorder
                    z: 20

                    RowLayout {
                        id: condRow
                        anchors.centerIn: parent
                        spacing: 8
                        Rectangle { width: 6; height: 6; radius: 3; color: root.coupling === "ac" ? Theme.tertiary : "#34D399" }
                        Text {
                            text: (root.coupling === "ac" ? "AC COUPLED (MEAN NULL)" : "DC COUPLED") +
                                  "  |  " + (root.lpfOn ? "LPF 5-TAP SMOOTH" : "FULL BANDWIDTH") +
                                  "  |  Y1:" + root.activeScope.cursorY1Ut.toFixed(1) + " Y2:" + root.activeScope.cursorY2Ut.toFixed(1) + " µT"
                            color: Theme.textOnSurfaceVariant
                            font.family: Theme.fontMono
                            font.pixelSize: 9
                        }
                    }
                }
            }

            // Bottom Oscilloscope Control Deck (68 px)
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 68
                color: Theme.surfaceContainerLow
                border.width: 1
                border.color: Theme.hairlineBorder

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 18

                    // Block 1: Timebase / Scale & Coupling
                    ColumnLayout {
                        spacing: 4
                        Text {
                            text: "TIMEBASE / COUPLING"
                            color: Theme.outline
                            font.family: Theme.fontSans
                            font.pixelSize: 9
                            font.weight: Font.Bold
                        }
                        RowLayout {
                            spacing: 4
                            Repeater {
                                model: [2.0, 4.0, 6.0, 12.0]
                                delegate: ActionButton {
                                    label: modelData.toFixed(0) + " s"
                                    active: Math.abs(root.windowSec - modelData) < 0.2
                                    buttonHeight: 24
                                    fontSize: 10
                                    onClicked: {
                                        root.windowSec = modelData
                                        syncAllScopes()
                                    }
                                }
                            }
                            ActionButton {
                                label: "−"
                                buttonHeight: 24; fontSize: 11
                                onClicked: {
                                    root.windowSec = Math.max(1.0, root.windowSec * 0.75)
                                    syncAllScopes()
                                }
                            }
                            ActionButton {
                                label: "+"
                                buttonHeight: 24; fontSize: 11
                                onClicked: {
                                    root.windowSec = Math.min(30.0, root.windowSec * 1.33)
                                    syncAllScopes()
                                }
                            }

                            Rectangle { width: 1; height: 18; color: Theme.hairlineBorder }

                            ActionButton {
                                label: root.coupling === "dc" ? "DC" : "AC"
                                active: root.coupling === "ac"
                                buttonHeight: 24; fontSize: 10
                                onClicked: {
                                    root.coupling = (root.coupling === "dc" ? "ac" : "dc")
                                    syncAllScopes()
                                }
                            }
                            ActionButton {
                                label: root.lpfOn ? "LPF" : "FULL"
                                active: root.lpfOn
                                buttonHeight: 24; fontSize: 10
                                onClicked: {
                                    root.lpfOn = !root.lpfOn
                                    syncAllScopes()
                                }
                            }
                        }
                    }

                    Rectangle { width: 1; height: 42; color: Theme.hairlineBorder }

                    // Block 2: Trigger Engine & Cursors
                    ColumnLayout {
                        spacing: 4
                        Text {
                            text: "TRIGGER ENGINE & CURSORS"
                            color: Theme.outline
                            font.family: Theme.fontSans
                            font.pixelSize: 9
                            font.weight: Font.Bold
                        }
                        RowLayout {
                            spacing: 4
                            Repeater {
                                model: ["auto", "norm", "single"]
                                delegate: ActionButton {
                                    label: modelData.toUpperCase()
                                    active: root.trigMode === modelData
                                    buttonHeight: 24
                                    fontSize: 9
                                    onClicked: {
                                        root.trigMode = modelData
                                        syncAllScopes()
                                    }
                                }
                            }
                            ActionButton {
                                label: "SRC: S" + root.trigCh + " " + (root.trigEdge === "rising" ? "↗" : "↘")
                                buttonHeight: 24; fontSize: 9
                                onClicked: {
                                    if (root.trigEdge === "rising") root.trigEdge = "falling"
                                    else {
                                        root.trigEdge = "rising"
                                        root.trigCh = (root.trigCh + 1) % 5
                                    }
                                    syncAllScopes()
                                }
                            }
                            ActionButton {
                                label: root.cursorsOn ? "cA/cB ON" : "cA/cB OFF"
                                active: root.cursorsOn
                                buttonHeight: 24; fontSize: 9
                                onClicked: {
                                    root.cursorsOn = !root.cursorsOn
                                    syncAllScopes()
                                }
                            }
                            ActionButton {
                                label: "RST CUR"
                                buttonHeight: 24; fontSize: 9
                                onClicked: {
                                    mainScope.resetCursors()
                                    scopeX.resetCursors()
                                    scopeY.resetCursors()
                                    scopeZ.resetCursors()
                                }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }
                }
            }
        }

        // ---------------------------------------------------------------------
        // RIGHT: Hardware Channels, Math Gradients & Live Stats (~315 px)
        // ---------------------------------------------------------------------
        Rectangle {
            Layout.preferredWidth: Math.min(325, Math.max(275, root.width * 0.23))
            Layout.fillHeight: true
            color: Theme.surfaceContainerLow
            border.width: 1
            border.color: Theme.hairlineBorder

            Flickable {
                anchors.fill: parent
                contentHeight: sideCol.implicitHeight + 16
                clip: true

                ColumnLayout {
                    id: sideCol
                    width: parent.width - 16
                    x: 8
                    y: 8
                    spacing: 10

                    // 1. Hardware Channels (5)
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: chCol.implicitHeight + 16
                        radius: Theme.radiusCard
                        color: Theme.surfaceContainer
                        border.width: 1
                        border.color: Theme.hairlineBorder

                        ColumnLayout {
                            id: chCol
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: "HARDWARE CHANNELS (5)"
                                    color: Theme.textOnSurface
                                    font.family: Theme.fontSans
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                    Layout.fillWidth: true
                                }
                                // Quick Axis Selector in 5-Ch Mode
                                RowLayout {
                                    spacing: 2
                                    Repeater {
                                        model: [
                                            { id: "mag", lbl: "|B|" },
                                            { id: "x",   lbl: "Bx" },
                                            { id: "y",   lbl: "By" },
                                            { id: "z",   lbl: "Bz" }
                                        ]
                                        delegate: ActionButton {
                                            label: modelData.lbl
                                            active: root.scopeLayout === "overlay" && root.axisComp === modelData.id
                                            buttonHeight: 18
                                            fontSize: 8
                                            onClicked: {
                                                root.axisComp = modelData.id
                                                root.scopeLayout = "overlay"
                                                syncAllScopes()
                                            }
                                        }
                                    }
                                }
                            }

                            Repeater {
                                model: root.activeScope.channelStats
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    height: 36
                                    radius: Theme.radiusControl
                                    property var chColors: ["#FFFFFF", "#9ECAFF", "#5894D4", "#9BCCF2", "#FEB960"]
                                    property color traceCol: chColors[modelData.index]
                                    property bool isEn: modelData.enabled

                                    color: isEn ? Theme.surfaceContainerHigh : Theme.surfaceContainerLowest
                                    border.width: 1
                                    border.color: root.focusSensor === modelData.index
                                                  ? Qt.rgba(traceCol.r, traceCol.g, traceCol.b, 0.55)
                                                  : Theme.hairlineBorder
                                    opacity: isEn ? 1.0 : 0.48

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        spacing: 7

                                        // Color swatch checkbox
                                        Rectangle {
                                            width: 12; height: 12; radius: 2
                                            color: isEn ? traceCol : "transparent"
                                            border.width: 1.5
                                            border.color: traceCol
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1
                                            Text {
                                                text: modelData.name
                                                color: Theme.textOnSurface
                                                font.family: Theme.fontSans
                                                font.pixelSize: 10
                                                font.weight: Font.DemiBold
                                            }
                                            Text {
                                                text: root.scopeLayout === "single_xyz"
                                                      ? "Axis: Full X/Y/Z/|B|"
                                                      : "Axis: " + (root.axisComp === "mag" ? "|B| Total" : "B" + root.axisComp + " Component")
                                                color: Theme.outline
                                                font.family: Theme.fontMono
                                                font.pixelSize: 8
                                            }
                                        }

                                        Text {
                                            text: (modelData.last >= 0 ? "+" : "") + modelData.last.toFixed(1) + " µT"
                                            color: isEn ? traceCol : Theme.outline
                                            font.family: Theme.fontMono
                                            font.pixelSize: 10
                                            font.weight: Font.Bold
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.toggleCh(modelData.index)
                                    }
                                }
                            }
                        }
                    }

                    // 2. Math Gradients & Vectors
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: mathCol.implicitHeight + 16
                        radius: Theme.radiusCard
                        color: Theme.surfaceContainer
                        border.width: 1
                        border.color: Theme.hairlineBorder

                        ColumnLayout {
                            id: mathCol
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 6

                            Text {
                                text: "MATH GRADIENTS & VECTORS"
                                color: Theme.textOnSurface
                                font.family: Theme.fontSans
                                font.pixelSize: 10
                                font.weight: Font.Bold
                            }

                            Repeater {
                                model: [
                                    { tag: "M1", desc: "dBz/dy (S2 − S1)", val: root.activeScope.gradBzDyUtMm.toFixed(3) + " µT/mm" },
                                    { tag: "M2", desc: "dBx/dx (S3 − S4)", val: root.activeScope.gradBxDxUtMm.toFixed(3) + " µT/mm" },
                                    { tag: "M3", desc: "|B| Array Mean",  val: root.activeScope.arrayMeanMagUt.toFixed(2) + " µT" }
                                ]
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    height: 26
                                    radius: Theme.radiusControl
                                    color: Theme.surfaceContainerLowest
                                    border.width: 1
                                    border.color: Theme.hairlineBorder

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 6
                                        anchors.rightMargin: 8
                                        spacing: 6

                                        Rectangle {
                                            width: 22; height: 16; radius: 2
                                            color: Qt.rgba(Theme.tertiary.r, Theme.tertiary.g, Theme.tertiary.b, 0.16)
                                            Text {
                                                anchors.centerIn: parent
                                                text: modelData.tag
                                                color: Theme.tertiary
                                                font.family: Theme.fontMono; font.pixelSize: 8; font.weight: Font.Bold
                                            }
                                        }
                                        Text {
                                            text: modelData.desc
                                            color: Theme.textOnSurfaceVariant
                                            font.family: Theme.fontMono; font.pixelSize: 9
                                            Layout.fillWidth: true
                                        }
                                        Text {
                                            text: modelData.val
                                            color: Theme.primaryFixed
                                            font.family: Theme.fontMono; font.pixelSize: 10; font.weight: Font.Bold
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 3. Live Statistical Measurements Table
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: statCol.implicitHeight + 16
                        radius: Theme.radiusCard
                        color: Theme.surfaceContainer
                        border.width: 1
                        border.color: Theme.hairlineBorder

                        ColumnLayout {
                            id: statCol
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 5

                            Text {
                                text: "LIVE STATISTICAL MEASUREMENTS (µT)"
                                color: Theme.textOnSurface
                                font.family: Theme.fontSans
                                font.pixelSize: 10
                                font.weight: Font.Bold
                            }

                            // Table Header
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "CH"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 8; Layout.preferredWidth: 52 }
                                Text { text: "MEAN"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 8; horizontalAlignment: Text.AlignRight; Layout.fillWidth: true }
                                Text { text: "VPP"; color: Theme.primary; font.family: Theme.fontMono; font.pixelSize: 8; horizontalAlignment: Text.AlignRight; Layout.fillWidth: true }
                                Text { text: "RMS"; color: Theme.outline; font.family: Theme.fontMono; font.pixelSize: 8; horizontalAlignment: Text.AlignRight; Layout.fillWidth: true }
                            }

                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.hairlineBorder }

                            Repeater {
                                model: root.activeScope.channelStats
                                delegate: RowLayout {
                                    Layout.fillWidth: true
                                    opacity: modelData.enabled ? 1.0 : 0.35
                                    property var chColors: ["#FFFFFF", "#9ECAFF", "#5894D4", "#9BCCF2", "#FEB960"]

                                    RowLayout {
                                        Layout.preferredWidth: 52
                                        spacing: 4
                                        Rectangle { width: 5; height: 5; radius: 3; color: chColors[modelData.index] }
                                        Text {
                                            text: "S" + modelData.index
                                            color: Theme.textOnSurface
                                            font.family: Theme.fontMono; font.pixelSize: 9; font.weight: Font.Bold
                                        }
                                    }
                                    Text {
                                        text: modelData.mean.toFixed(1)
                                        color: Theme.textOnSurfaceVariant
                                        font.family: Theme.fontMono; font.pixelSize: 9
                                        horizontalAlignment: Text.AlignRight; Layout.fillWidth: true
                                    }
                                    Text {
                                        text: modelData.vpp.toFixed(2)
                                        color: Theme.primary
                                        font.family: Theme.fontMono; font.pixelSize: 9; font.weight: Font.Bold
                                        horizontalAlignment: Text.AlignRight; Layout.fillWidth: true
                                    }
                                    Text {
                                        text: modelData.rms.toFixed(1)
                                        color: Theme.textOnSurface
                                        font.family: Theme.fontMono; font.pixelSize: 9
                                        horizontalAlignment: Text.AlignRight; Layout.fillWidth: true
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
