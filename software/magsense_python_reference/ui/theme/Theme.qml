pragma Singleton
import QtQuick

QtObject {
    // =========================================================================
    // DESIGN.md — Precision Lab Instrumentation Color Tokens
    // =========================================================================
    readonly property color surface:                  "#101319"
    readonly property color surfaceDim:               "#101319"
    readonly property color surfaceBright:            "#363940"
    readonly property color surfaceContainerLowest:   "#0b0e14"
    readonly property color surfaceContainerLow:      "#191c22"
    readonly property color surfaceContainer:         "#1d2026"
    readonly property color surfaceContainerHigh:     "#272a30"
    readonly property color surfaceContainerHighest:  "#32353b"
    readonly property color viewportBg:               "#07090d"

    readonly property color textOnSurface:                "#e1e2eb"
    readonly property color textOnSurfaceVariant:         "#c1c7d1"
    readonly property color outline:                  "#8b919b"
    readonly property color outlineVariant:           "#414750"
    readonly property color hairlineBorder:           "#262c38"

    readonly property color primary:                  "#9ecaff"
    readonly property color textOnPrimary:                "#003258"
    readonly property color primaryContainer:         "#5894d4"
    readonly property color textOnPrimaryContainer:       "#002b4d"
    readonly property color primaryFixed:             "#d1e4ff"

    readonly property color secondary:                "#9bccf2"
    readonly property color secondaryContainer:       "#104b6b"
    readonly property color textOnSecondaryContainer:     "#8abbdf"

    readonly property color tertiary:                 "#feb960"
    readonly property color textOnTertiary:               "#472a00"
    readonly property color tertiaryContainer:        "#c18431"

    readonly property color error:                    "#ffb4ab"
    readonly property color errorText:                "#690005"
    readonly property color errorContainer:           "#93000a"
    readonly property color success:                  "#34d399"

    // =========================================================================
    // Compatibility Aliases (Clean migration across shared components)
    // =========================================================================
    readonly property color bgCanvas:                 surfaceContainerLowest
    readonly property color bgSidebar:                surfaceContainerLowest
    readonly property color bgHeader:                 surfaceContainerLowest
    readonly property color bgCard:                   surfaceContainer
    readonly property color bgCardElevated:           surfaceContainerHigh
    readonly property color bgInset:                  surfaceContainerLowest
    readonly property color bgControl:                surfaceContainerHigh
    readonly property color bgControlHover:           surfaceBright

    readonly property color borderSubtle:             hairlineBorder
    readonly property color borderBright:             outlineVariant
    readonly property color borderCyan:               primary

    readonly property color accentCyan:               primary
    readonly property color accentBlue:               primaryContainer
    readonly property color accentTeal:               success
    readonly property color accentAmber:              tertiary
    readonly property color accentCoral:              error
    readonly property color accentViolet:             "#a78bfa"

    readonly property color traceX:                   "#8b919b"
    readonly property color traceY:                   "#9bccf2"
    readonly property color traceZ:                   "#5894d4"
    readonly property color traceMag:                 "#ffffff"

    readonly property color textPrimary:              textOnSurface
    readonly property color textSecondary:            textOnSurfaceVariant
    readonly property color textMuted:                outline

    // =========================================================================
    // Typography & Architectural Geometry
    // =========================================================================
    readonly property string fontSans:                "Segoe UI"
    readonly property string fontMono:                "Consolas"

    readonly property int radiusSm:                   2
    readonly property int radiusControl:              4
    readonly property int radiusCard:                 4
    readonly property int radiusLg:                   8

    readonly property int spaceXs:                    4
    readonly property int spaceSm:                    8
    readonly property int spaceMd:                    12
    readonly property int spaceLg:                    16
    readonly property int padCard:                    12
    readonly property int gapGrid:                    8

    readonly property int animFast:                   120
    readonly property int animNormal:                 200
}
