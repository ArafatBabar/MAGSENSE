import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "theme"
import "components"
import "views"

ApplicationWindow {
    id: win
    width: 1360
    height: 860
    minimumWidth: 360
    minimumHeight: 360
    visible: true
    title: "magsense@megnito:~$ magsense-studio"
    color: Theme.bgCanvas

    property int currentTab: 0
    readonly property bool isMobileLandscape: (Qt.platform.os === "android") ? true : (width < 960 || height < 520)
    readonly property bool isNarrowPortrait: (Qt.platform.os === "android") ? false : (width < 620 && height >= 520)

    onClosing: studioController.shutdown()

    function shortPortLabel(port) {
        if (!port || port.length === 0) return "CDC"
        var prefix = "/dev/bus/usb/"
        if (port.indexOf(prefix) === 0) return port.slice(prefix.length)
        return port
    }

    Shortcut { sequence: "1"; onActivated: win.currentTab = 0 }
    Shortcut { sequence: "2"; onActivated: win.currentTab = 1 }
    Shortcut { sequence: "3"; onActivated: win.currentTab = 2 }
    Shortcut { sequence: "4"; onActivated: win.currentTab = 3 }
    Shortcut { sequence: "5"; onActivated: win.currentTab = 4 }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 1. TOP INSTRUMENTATION STATUS BAR (44px Desktop / 32px Mobile Landscape)
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: win.isMobileLandscape ? 34 : 44
            color: Theme.bgPanel

            Rectangle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                height: 1; color: Theme.borderSubtle
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: win.isMobileLandscape ? 8 : 12
                anchors.rightMargin: win.isMobileLandscape ? 8 : 12
                spacing: win.isMobileLandscape ? 6 : 10

                // Stitch Magnetic Field Topology Logo Mark
                Rectangle {
                    Layout.preferredWidth: win.isMobileLandscape ? 22 : 28
                    Layout.preferredHeight: win.isMobileLandscape ? 22 : 28
                    color: "#15191F"
                    border.width: 1
                    border.color: Theme.btnBorder
                    radius: Theme.radiusControl
                    clip: true

                    Image {
                        anchors.fill: parent
                        anchors.margins: 1
                        source: "qrc:/qml/assets/magsense_logo.png"
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        mipmap: true
                    }
                }

                Text {
                    text: win.isMobileLandscape ? "magsense:~$" : "magsense@megnito:~$"
                    color: Theme.textBright
                    font.family: Theme.fontMono
                    font.pixelSize: win.isMobileLandscape ? 12 : 13
                    font.weight: Font.Bold
                }

                Text {
                    visible: !win.isMobileLandscape
                    text: "|"
                    color: Theme.borderSubtle
                    font.family: Theme.fontMono
                    font.pixelSize: 13
                }

                // Mode Badge: SIM (Amber) / USB:<port> (Active Gray) / OFFLINE (Fault Red)
                Rectangle {
                    Layout.preferredHeight: win.isMobileLandscape ? 22 : 24
                    Layout.preferredWidth: Math.min(win.isMobileLandscape ? 92 : 168, statusTxt.implicitWidth + (win.isMobileLandscape ? 10 : 14))
                    radius: Theme.radiusControl
                    color: studioController.hardwareActive
                           ? Theme.btnActive
                           : (studioController.simulationActive ? Theme.warnAmber : Theme.errorRed)
                    border.width: studioController.hardwareActive ? 1 : 0
                    border.color: Theme.btnBorderActive

                    Text {
                        id: statusTxt
                        anchors.fill: parent
                        anchors.leftMargin: win.isMobileLandscape ? 4 : 6
                        anchors.rightMargin: win.isMobileLandscape ? 4 : 6
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideMiddle
                        text: studioController.hardwareActive
                              ? ("USB:" + win.shortPortLabel(studioController.selectedPort))
                              : (studioController.simulationActive ? "SIM" : "OFFLINE")
                        color: studioController.hardwareActive ? Theme.textBright : Theme.bgCanvas
                        font.family: Theme.fontMono
                        font.pixelSize: win.isMobileLandscape ? 10 : 12
                        font.weight: Font.Bold
                    }
                }

                // Sensor Mask Badge
                Rectangle {
                    visible: !win.isNarrowPortrait
                    Layout.preferredHeight: win.isMobileLandscape ? 22 : 24
                    Layout.preferredWidth: maskTxt.implicitWidth + (win.isMobileLandscape ? 10 : 14)
                    radius: Theme.radiusControl
                    color: Theme.bgPanelElevated
                    border.width: 1
                    border.color: (studioController.sourceActive && studioController.activeSensorsCount < 5)
                                  ? Theme.errorRed : Theme.borderSubtle

                    Text {
                        id: maskTxt
                        anchors.centerIn: parent
                        text: (win.isMobileLandscape ? "0x" : "mask=0x")
                              + studioController.activeMask.toString(16).toUpperCase().padStart(2, "0")
                              + " (" + studioController.activeSensorsCount + "/5)"
                        color: (studioController.sourceActive && studioController.activeSensorsCount < 5)
                               ? Theme.errorRed : Theme.textPrimary
                        font.family: Theme.fontMono
                        font.pixelSize: win.isMobileLandscape ? 11 : 12
                        font.weight: Font.Medium
                    }
                }

                Text {
                    visible: !win.isMobileLandscape
                    text: "|"
                    color: Theme.borderSubtle
                    font.family: Theme.fontMono
                    font.pixelSize: 13
                }

                RowLayout {
                    visible: !win.isNarrowPortrait
                    spacing: 5
                    Text {
                        text: "HDG"
                        color: Theme.textSecondary
                        font.family: Theme.fontSans
                        font.pixelSize: win.isMobileLandscape ? 11 : 12
                        font.weight: Font.Bold
                    }
                    Text {
                        text: studioController.sourceActive
                              ? (studioController.compassHeadingDeg.toFixed(1) + "° " + studioController.compassCardinal)
                              : "---"
                        color: Theme.textBright
                        font.family: Theme.fontDisplay
                        font.pixelSize: win.isMobileLandscape ? 14 : 17
                        font.weight: Font.Bold
                    }
                }

                Text {
                    visible: !win.isMobileLandscape
                    text: "|"
                    color: Theme.borderSubtle
                    font.family: Theme.fontMono
                    font.pixelSize: 13
                }

                Text {
                    visible: !win.isNarrowPortrait
                    text: studioController.actualRateHz.toFixed(1) + (win.isMobileLandscape ? "Hz" : " Hz")
                    color: Theme.textPrimary
                    font.family: Theme.fontDisplay
                    font.pixelSize: win.isMobileLandscape ? 13 : 15
                    font.weight: Font.Bold
                }

                Item { Layout.fillWidth: true }

                ToolChip {
                    label: "[usb]"
                    active: studioController.hardwareActive
                    buttonHeight: win.isMobileLandscape ? 26 : 28
                    fontSize: win.isMobileLandscape ? 11 : 12
                    horizPad: win.isMobileLandscape ? 7 : 10
                    minChipWidth: win.isMobileLandscape ? 42 : 54
                    onClicked: studioController.hardwareActive
                               ? studioController.exitToDisconnected()
                               : studioController.attemptHardwareConnect()
                }

                ToolChip {
                    label: "[sim]"
                    active: studioController.simulationActive
                    warningTone: true
                    buttonHeight: win.isMobileLandscape ? 26 : 28
                    fontSize: win.isMobileLandscape ? 11 : 12
                    horizPad: win.isMobileLandscape ? 7 : 10
                    minChipWidth: win.isMobileLandscape ? 42 : 54
                    onClicked: studioController.simulationActive
                               ? studioController.exitToDisconnected()
                               : studioController.enterSimulationMode()
                }

                ToolChip {
                    visible: studioController.sourceActive
                    label: studioController.isZeroed ? "[zeroed]" : "[zero]"
                    active: studioController.isZeroed
                    buttonHeight: win.isMobileLandscape ? 26 : 28
                    fontSize: win.isMobileLandscape ? 11 : 12
                    horizPad: win.isMobileLandscape ? 7 : 10
                    minChipWidth: win.isMobileLandscape ? 46 : 58
                    onClicked: studioController.isZeroed
                               ? studioController.clearBaseline()
                               : studioController.zeroBaseline()
                }

                ToolChip {
                    visible: studioController.sourceActive
                    label: studioController.streaming ? "[pause]" : "[start]"
                    active: studioController.streaming
                    buttonHeight: win.isMobileLandscape ? 26 : 28
                    fontSize: win.isMobileLandscape ? 11 : 12
                    horizPad: win.isMobileLandscape ? 7 : 10
                    minChipWidth: win.isMobileLandscape ? 48 : 60
                    onClicked: studioController.streaming
                               ? studioController.pauseAcquisition()
                               : studioController.startAcquisition()
                }
            }
        }

        // 2. CENTRAL WORKSPACE
        StackLayout {
            id: stack
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: win.currentTab

            HomeView {
                isMobileLandscape: win.isMobileLandscape
                isNarrowPortrait: win.isNarrowPortrait
                onNavigateTo: function(tabIdx) { win.currentTab = tabIdx }
            }
            CameraView {
                isMobileLandscape: win.isMobileLandscape
                isNarrowPortrait: win.isNarrowPortrait
            }
            Field3DView {
                isMobileLandscape: win.isMobileLandscape
                isNarrowPortrait: win.isNarrowPortrait
            }
            DataView {
                isMobileLandscape: win.isMobileLandscape
                isNarrowPortrait: win.isNarrowPortrait
            }
            SettingsView {
                isMobileLandscape: win.isMobileLandscape
                isNarrowPortrait: win.isNarrowPortrait
            }
        }

        // 3. PERSISTENT TMUX-STYLE BOTTOM NAVIGATION BAR (44px Desktop / 34px Mobile Landscape)
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: win.isMobileLandscape ? 34 : 44
            color: Theme.bgPanel

            Rectangle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                height: 1; color: Theme.borderSubtle
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: win.isMobileLandscape ? 8 : 12
                anchors.rightMargin: win.isMobileLandscape ? 8 : 12
                spacing: win.isMobileLandscape ? 4 : 8

                Repeater {
                    model: [
                        { idx: 0, label: "home",    shortLabel: "home",    badge: "1" },
                        { idx: 1, label: "cam2d",   shortLabel: "cam2d",   badge: "2" },
                        { idx: 2, label: "lidar3d", shortLabel: "lidar3d", badge: "3" },
                        { idx: 3, label: "stream",  shortLabel: "stream",  badge: "4" },
                        { idx: 4, label: "config",  shortLabel: "cfg",     badge: "5" }
                    ]
                    delegate: NavBarButton {
                        Layout.fillWidth: win.isNarrowPortrait
                        label: win.isMobileLandscape ? modelData.shortLabel : modelData.label
                        badge: modelData.badge
                        compact: win.isMobileLandscape
                        active: win.currentTab === modelData.idx
                        onClicked: win.currentTab = modelData.idx
                    }
                }

                Item {
                    visible: !win.isNarrowPortrait
                    Layout.fillWidth: true
                }

                RowLayout {
                    visible: !win.isNarrowPortrait
                    spacing: win.isMobileLandscape ? 8 : 12

                    Text {
                        visible: !win.isMobileLandscape
                        text: "session:0"
                        color: Theme.textSecondary
                        font.family: Theme.fontMono
                        font.pixelSize: 12
                    }
                    Text {
                        visible: studioController.recording
                        text: "REC:" + studioController.recordedRows
                        color: Theme.warnAmber
                        font.family: Theme.fontMono
                        font.pixelSize: win.isMobileLandscape ? 11 : 12
                        font.weight: Font.Bold
                    }
                    Text {
                        text: win.width + "x" + win.height
                        color: Theme.textSecondary
                        font.family: Theme.fontMono
                        font.pixelSize: win.isMobileLandscape ? 11 : 12
                    }
                    Text {
                        text: studioController.uiRefreshHz + " FPS"
                        color: Theme.textPrimary
                        font.family: Theme.fontMono
                        font.pixelSize: win.isMobileLandscape ? 11 : 12
                        font.weight: Font.Bold
                    }
                }
            }
        }
    }
}
