pragma Singleton
import QtQuick

QtObject {
    // Strict Neutral Grayscale Linux Terminal Palette (Stitch Design System)
    readonly property color bgCanvas:        "#0A0A0B"  // Root obsidian viewport
    readonly property color bgPanel:         "#121315"  // Top bar, nav bar, action strip, dock panes
    readonly property color bgPanelElevated: "#1A1C1F"  // Cards, zebra rows, readout wells
    readonly property color bgControl:       "#24272B"  // Hovered controls & interactive rows
    readonly property color bgHighlight:     "#31363E"  // Active / focused fill

    // Distinct Button Tokens (high visibility against #121315 / #1A1C1F)
    readonly property color btnRest:         "#1F2227"  // Button rest fill
    readonly property color btnActive:       "#31363E"  // Button active/selected fill
    readonly property color btnBorder:       "#444952"  // Crisp 1px button rest border
    readonly property color btnBorderHover:  "#6B727D"  // Button hover border
    readonly property color btnBorderActive: "#8E95A0"  // Bright button active border

    // Pane Structural Borders
    readonly property color borderSubtle:    "#2A2D33"  // Inactive 1px pane border
    readonly property color borderActive:    "#606670"  // Active / focused 1px pane border
    readonly property color borderBright:    "#8E95A0"  // Highlighted outline

    // Text Hierarchy
    readonly property color textBright:      "#FFFFFF"  // Hero metrics, |B| totals, active labels
    readonly property color textPrimary:     "#E5E7EB"  // Body text & primary telemetry
    readonly property color textSecondary:   "#9CA3AF"  // Headers, labels, metadata
    readonly property color textMuted:       "#6B727D"  // Dim hints & coordinates

    // Reserved Semantic Accents ONLY (SIM/cal, Fault/OFFLINE, Compass N/S)
    readonly property color warnAmber:       "#E0A444"  // Active calibration & SIM mode badge
    readonly property color warnAmberBg:     "#2A2112"  // Subtle dark amber well for active toggles
    readonly property color errorRed:        "#E86161"  // OFFLINE sensors & fault alerts
    readonly property color compassNorth:    "#E05A5A"  // Compass North needle
    readonly property color compassSouth:    "#60A5FA"  // Compass South needle

    // Legacy neutral aliases kept for compatibility
    readonly property color accentBlue:      "#E5E7EB"
    readonly property color accentBlueSoft:  "#9CA3AF"
    readonly property color accentGreen:     "#FFFFFF"

    // Square Engineering Geometry (0px panes, 2px interactive controls/cards)
    readonly property int radiusPane:        0
    readonly property int radiusControl:     2

    // Spacing (4px base grid)
    readonly property int gutter2xs:         2
    readonly property int gutterXs:          4
    readonly property int gutterSm:          8
    readonly property int gutterMd:          12
    readonly property int gutterLg:          16

    // Platform-native crisp instrumentation typography
    readonly property string fontSans:       Qt.platform.os === "android" ? "Roboto" : "Segoe UI"
    readonly property string fontDisplay:    Qt.platform.os === "android" ? "Roboto" : "Bahnschrift"
    readonly property string fontMono:       Qt.platform.os === "android" ? "Roboto Mono" : "Consolas"
}
