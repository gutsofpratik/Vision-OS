pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassSettings
// Network / Energy / Menu Bar / Desktop & Dock / Spotlight /
// Wallpaper panes (Pratik refs Dec 18). Real data from Backend.
// Superseded by the Team1 panes and NOT shipped (see CMakeLists);
// kept consistent anyway: rows the shell renders (Dock/Menu Bar/
// widgets) read/write the shared customize/* store like
// Team1PersonalPane, never a Settings-local copy. Other preferences
// persist locally via QSettings and say so — no fake effect.
Flickable {
    id: root
    property string pane: "Network"
    contentHeight: col.implicitHeight + 48; clip: true
    boundsBehavior: Flickable.StopAtBounds
    QtObject { id: prefs
        property string category: "glass-settings-panes"
        property string dockPosition: "bottom"
        property bool dockMagnify: true
        property bool dockAutoHide: false
        property bool menuClockSeconds: false
        property bool spotlightApps: true
        property bool spotlightFiles: true
        property string wallpaper: "First Light"
        property string menuAutoHide: "Never"
        property bool menuBackground: true
        property string menuRecent: "10"
        property bool ctrlWifi: true
        property bool ctrlBluetooth: true
        property bool ctrlSound: true
        property bool ctrlBattery: true
        property string showWhenActive: "Always"
        property real dockSize: 0.5
        property real dockMag: 0.5
        property string dockAnimation: "Genie"
        property string dockDoubleClick: "Zoom"
        property bool stageManager: false
        property bool widgetsOnDesktop: true
        property bool tiling: true
        property bool tilingMargins: true
        property bool mcGroupWindows: true
        property bool mcSeparateSpaces: true
        property bool mcAutoRearrange: true
        property bool mcSwitchAppSpace: true
        property string hotCornerTL: "Mission Control"
        property string hotCornerTR: "Search"
        property string hotCornerBL: "Desktop"
        property string hotCornerBR: "Lock Screen"
        property bool searchRelated: true
        property bool searchHistory: true
        property bool searchImprove: false
        property bool searchClipboard: true
        property string notifPreviews: "When unlocked"
        property bool notifSleeping: false
        property bool notifLocked: true
        property bool notifMirroring: false
        property bool notifAppAllow: true
        property string notifAlertStyle: "Temporary"
        property bool notifTimeSensitive: true
        property bool notifBadge: true
        property bool notifSound: true
        property string notifGrouping: "Automatic"
        property bool focusDnd: false
        property bool focusStatus: true
        property string lockDisplayOff: "10 minutes"
        property string lockRequirePassword: "Immediately"
        property bool lockShowUser: true
        property bool lockShowHints: false
        property bool lockShowMessage: false
        property string lockSwitching: "Full name"
        property bool lockPowerButtons: true
        property string wallpaperFill: "Fill Screen"
        property bool wallpaperAllSpaces: true
        property string clockAppearance: "Glass"
        property real keyRepeat: 0.7
        property real keyDelay: 0.4
        property string fnKey: "Show Emoji & Symbols"
        property bool keyboardNavigation: false
        property bool dictation: false
        property real mouseTracking: 0.5
        property bool mouseNatural: true
        property string mouseSecondary: "Click Right Side"
        property real mouseDouble: 0.5
        property real mouseScroll: 0.5
        property string defaultPrinter: "Last Printer Used"
        property string defaultPaper: "A4"
        property bool _loaded: false
        Component.onCompleted: {
            dockPosition = Backend.prefGet(category, "dockPosition", dockPosition)
            dockMagnify = Backend.sharedGet("customize/desktop-dock-magnification",
                Backend.prefGet(category, "dockMagnify", dockMagnify))
            dockAutoHide = Backend.sharedGet("customize/desktop-dock-automatically-hide-and-show-the-dock",
                Backend.prefGet(category, "dockAutoHide", dockAutoHide))
            menuClockSeconds = Backend.sharedGet("customize/menu-bar-show-seconds",
                Backend.prefGet(category, "menuClockSeconds", menuClockSeconds))
            spotlightApps = Backend.prefGet(category, "spotlightApps", spotlightApps)
            spotlightFiles = Backend.prefGet(category, "spotlightFiles", spotlightFiles)
            wallpaper = Backend.prefGet(category, "wallpaper", wallpaper)
            menuAutoHide = Backend.prefGet(category, "menuAutoHide", menuAutoHide)
            menuBackground = Backend.sharedGet("customize/menu-bar-show-menu-bar-background",
                Backend.prefGet(category, "menuBackground", menuBackground))
            menuRecent = Backend.prefGet(category, "menuRecent", menuRecent)
            ctrlWifi = Backend.sharedGet("customize/menu-bar-wi-fi",
                Backend.prefGet(category, "ctrlWifi", ctrlWifi))
            ctrlBluetooth = Backend.sharedGet("customize/menu-bar-bluetooth",
                Backend.prefGet(category, "ctrlBluetooth", ctrlBluetooth))
            ctrlSound = Backend.sharedGet("customize/menu-bar-sound",
                Backend.prefGet(category, "ctrlSound", ctrlSound))
            ctrlBattery = Backend.sharedGet("customize/menu-bar-battery",
                Backend.prefGet(category, "ctrlBattery", ctrlBattery))
            showWhenActive = Backend.prefGet(category, "showWhenActive", showWhenActive)
            dockSize = Backend.sharedGet("customize/desktop-dock-size",
                Backend.prefGet(category, "dockSize", dockSize))
            dockMag = Backend.sharedGet("customize/desktop-dock-magnification-amount",
                Backend.prefGet(category, "dockMag", dockMag))
            dockAnimation = Backend.prefGet(category, "dockAnimation", dockAnimation)
            dockDoubleClick = Backend.prefGet(category, "dockDoubleClick", dockDoubleClick)
            stageManager = Backend.prefGet(category, "stageManager", stageManager)
            widgetsOnDesktop = Backend.sharedGet("customize/desktop-dock-show-widgets-on-desktop",
                Backend.prefGet(category, "widgetsOnDesktop", widgetsOnDesktop))
            tiling = Backend.prefGet(category, "tiling", tiling)
            tilingMargins = Backend.prefGet(category, "tilingMargins", tilingMargins)
            mcGroupWindows = Backend.prefGet(category, "mcGroupWindows", mcGroupWindows)
            mcSeparateSpaces = Backend.prefGet(category, "mcSeparateSpaces", mcSeparateSpaces)
            mcAutoRearrange = Backend.prefGet(category, "mcAutoRearrange", mcAutoRearrange)
            mcSwitchAppSpace = Backend.prefGet(category, "mcSwitchAppSpace", mcSwitchAppSpace)
            hotCornerTL = Backend.prefGet(category, "hotCornerTL", hotCornerTL)
            hotCornerTR = Backend.prefGet(category, "hotCornerTR", hotCornerTR)
            hotCornerBL = Backend.prefGet(category, "hotCornerBL", hotCornerBL)
            hotCornerBR = Backend.prefGet(category, "hotCornerBR", hotCornerBR)
            searchRelated = Backend.prefGet(category, "searchRelated", searchRelated)
            searchHistory = Backend.prefGet(category, "searchHistory", searchHistory)
            searchImprove = Backend.prefGet(category, "searchImprove", searchImprove)
            searchClipboard = Backend.prefGet(category, "searchClipboard", searchClipboard)
            notifPreviews = Backend.prefGet(category, "notifPreviews", notifPreviews)
            notifSleeping = Backend.prefGet(category, "notifSleeping", notifSleeping)
            notifLocked = Backend.prefGet(category, "notifLocked", notifLocked)
            notifMirroring = Backend.prefGet(category, "notifMirroring", notifMirroring)
            notifAppAllow = Backend.prefGet(category, "notifAppAllow", notifAppAllow)
            notifAlertStyle = Backend.prefGet(category, "notifAlertStyle", notifAlertStyle)
            notifTimeSensitive = Backend.prefGet(category, "notifTimeSensitive", notifTimeSensitive)
            notifBadge = Backend.prefGet(category, "notifBadge", notifBadge)
            notifSound = Backend.prefGet(category, "notifSound", notifSound)
            notifGrouping = Backend.prefGet(category, "notifGrouping", notifGrouping)
            focusDnd = Backend.prefGet(category, "focusDnd", focusDnd)
            focusStatus = Backend.prefGet(category, "focusStatus", focusStatus)
            lockDisplayOff = Backend.prefGet(category, "lockDisplayOff", lockDisplayOff)
            lockRequirePassword = Backend.prefGet(category, "lockRequirePassword", lockRequirePassword)
            lockShowUser = Backend.prefGet(category, "lockShowUser", lockShowUser)
            lockShowHints = Backend.prefGet(category, "lockShowHints", lockShowHints)
            lockShowMessage = Backend.prefGet(category, "lockShowMessage", lockShowMessage)
            lockSwitching = Backend.prefGet(category, "lockSwitching", lockSwitching)
            lockPowerButtons = Backend.prefGet(category, "lockPowerButtons", lockPowerButtons)
            wallpaperFill = Backend.prefGet(category, "wallpaperFill", wallpaperFill)
            wallpaperAllSpaces = Backend.prefGet(category, "wallpaperAllSpaces", wallpaperAllSpaces)
            clockAppearance = Backend.prefGet(category, "clockAppearance", clockAppearance)
            keyRepeat = Backend.prefGet(category, "keyRepeat", keyRepeat)
            keyDelay = Backend.prefGet(category, "keyDelay", keyDelay)
            fnKey = Backend.prefGet(category, "fnKey", fnKey)
            keyboardNavigation = Backend.prefGet(category, "keyboardNavigation", keyboardNavigation)
            dictation = Backend.prefGet(category, "dictation", dictation)
            mouseTracking = Backend.prefGet(category, "mouseTracking", mouseTracking)
            mouseNatural = Backend.prefGet(category, "mouseNatural", mouseNatural)
            mouseSecondary = Backend.prefGet(category, "mouseSecondary", mouseSecondary)
            mouseDouble = Backend.prefGet(category, "mouseDouble", mouseDouble)
            mouseScroll = Backend.prefGet(category, "mouseScroll", mouseScroll)
            defaultPrinter = Backend.prefGet(category, "defaultPrinter", defaultPrinter)
            defaultPaper = Backend.prefGet(category, "defaultPaper", defaultPaper)
            _loaded = true }
        onDockPositionChanged: if (_loaded) Backend.prefSet(category, "dockPosition", dockPosition)
        onDockMagnifyChanged: if (_loaded) Backend.sharedSet("customize/desktop-dock-magnification", dockMagnify)
        onDockAutoHideChanged: if (_loaded) Backend.sharedSet("customize/desktop-dock-automatically-hide-and-show-the-dock", dockAutoHide)
        onMenuClockSecondsChanged: if (_loaded) Backend.sharedSet("customize/menu-bar-show-seconds", menuClockSeconds)
        onSpotlightAppsChanged: if (_loaded) Backend.prefSet(category, "spotlightApps", spotlightApps)
        onSpotlightFilesChanged: if (_loaded) Backend.prefSet(category, "spotlightFiles", spotlightFiles)
        onWallpaperChanged: if (_loaded) Backend.prefSet(category, "wallpaper", wallpaper)
        onMenuAutoHideChanged: if (_loaded) Backend.prefSet(category, "menuAutoHide", menuAutoHide)
        onMenuBackgroundChanged: if (_loaded) Backend.sharedSet("customize/menu-bar-show-menu-bar-background", menuBackground)
        onMenuRecentChanged: if (_loaded) Backend.prefSet(category, "menuRecent", menuRecent)
        onCtrlWifiChanged: if (_loaded) Backend.sharedSet("customize/menu-bar-wi-fi", ctrlWifi)
        onCtrlBluetoothChanged: if (_loaded) Backend.sharedSet("customize/menu-bar-bluetooth", ctrlBluetooth)
        onCtrlSoundChanged: if (_loaded) Backend.sharedSet("customize/menu-bar-sound", ctrlSound)
        onCtrlBatteryChanged: if (_loaded) Backend.sharedSet("customize/menu-bar-battery", ctrlBattery)
        onShowWhenActiveChanged: if (_loaded) Backend.prefSet(category, "showWhenActive", showWhenActive)
        onDockSizeChanged: if (_loaded) Backend.sharedSet("customize/desktop-dock-size", dockSize)
        onDockMagChanged: if (_loaded) Backend.sharedSet("customize/desktop-dock-magnification-amount", dockMag)
        onDockAnimationChanged: if (_loaded) Backend.prefSet(category, "dockAnimation", dockAnimation)
        onDockDoubleClickChanged: if (_loaded) Backend.prefSet(category, "dockDoubleClick", dockDoubleClick)
        onStageManagerChanged: if (_loaded) Backend.prefSet(category, "stageManager", stageManager)
        onWidgetsOnDesktopChanged: if (_loaded) Backend.sharedSet("customize/desktop-dock-show-widgets-on-desktop", widgetsOnDesktop)
        onTilingChanged: if (_loaded) Backend.prefSet(category, "tiling", tiling)
        onTilingMarginsChanged: if (_loaded) Backend.prefSet(category, "tilingMargins", tilingMargins)
        onMcGroupWindowsChanged: if (_loaded) Backend.prefSet(category, "mcGroupWindows", mcGroupWindows)
        onMcSeparateSpacesChanged: if (_loaded) Backend.prefSet(category, "mcSeparateSpaces", mcSeparateSpaces)
        onMcAutoRearrangeChanged: if (_loaded) Backend.prefSet(category, "mcAutoRearrange", mcAutoRearrange)
        onMcSwitchAppSpaceChanged: if (_loaded) Backend.prefSet(category, "mcSwitchAppSpace", mcSwitchAppSpace)
        onHotCornerTLChanged: if (_loaded) Backend.prefSet(category, "hotCornerTL", hotCornerTL)
        onHotCornerTRChanged: if (_loaded) Backend.prefSet(category, "hotCornerTR", hotCornerTR)
        onHotCornerBLChanged: if (_loaded) Backend.prefSet(category, "hotCornerBL", hotCornerBL)
        onHotCornerBRChanged: if (_loaded) Backend.prefSet(category, "hotCornerBR", hotCornerBR)
        onSearchRelatedChanged: if (_loaded) Backend.prefSet(category, "searchRelated", searchRelated)
        onSearchHistoryChanged: if (_loaded) Backend.prefSet(category, "searchHistory", searchHistory)
        onSearchImproveChanged: if (_loaded) Backend.prefSet(category, "searchImprove", searchImprove)
        onSearchClipboardChanged: if (_loaded) Backend.prefSet(category, "searchClipboard", searchClipboard)
        onNotifPreviewsChanged: if (_loaded) Backend.prefSet(category, "notifPreviews", notifPreviews)
        onNotifSleepingChanged: if (_loaded) Backend.prefSet(category, "notifSleeping", notifSleeping)
        onNotifLockedChanged: if (_loaded) Backend.prefSet(category, "notifLocked", notifLocked)
        onNotifMirroringChanged: if (_loaded) Backend.prefSet(category, "notifMirroring", notifMirroring)
        onNotifAppAllowChanged: if (_loaded) Backend.prefSet(category, "notifAppAllow", notifAppAllow)
        onNotifAlertStyleChanged: if (_loaded) Backend.prefSet(category, "notifAlertStyle", notifAlertStyle)
        onNotifTimeSensitiveChanged: if (_loaded) Backend.prefSet(category, "notifTimeSensitive", notifTimeSensitive)
        onNotifBadgeChanged: if (_loaded) Backend.prefSet(category, "notifBadge", notifBadge)
        onNotifSoundChanged: if (_loaded) Backend.prefSet(category, "notifSound", notifSound)
        onNotifGroupingChanged: if (_loaded) Backend.prefSet(category, "notifGrouping", notifGrouping)
        onFocusDndChanged: if (_loaded) Backend.prefSet(category, "focusDnd", focusDnd)
        onFocusStatusChanged: if (_loaded) Backend.prefSet(category, "focusStatus", focusStatus)
        onLockDisplayOffChanged: if (_loaded) Backend.prefSet(category, "lockDisplayOff", lockDisplayOff)
        onLockRequirePasswordChanged: if (_loaded) Backend.prefSet(category, "lockRequirePassword", lockRequirePassword)
        onLockShowUserChanged: if (_loaded) Backend.prefSet(category, "lockShowUser", lockShowUser)
        onLockShowHintsChanged: if (_loaded) Backend.prefSet(category, "lockShowHints", lockShowHints)
        onLockShowMessageChanged: if (_loaded) Backend.prefSet(category, "lockShowMessage", lockShowMessage)
        onLockSwitchingChanged: if (_loaded) Backend.prefSet(category, "lockSwitching", lockSwitching)
        onLockPowerButtonsChanged: if (_loaded) Backend.prefSet(category, "lockPowerButtons", lockPowerButtons)
        onWallpaperFillChanged: if (_loaded) Backend.prefSet(category, "wallpaperFill", wallpaperFill)
        onWallpaperAllSpacesChanged: if (_loaded) Backend.prefSet(category, "wallpaperAllSpaces", wallpaperAllSpaces)
        onClockAppearanceChanged: if (_loaded) Backend.prefSet(category, "clockAppearance", clockAppearance)
        onKeyRepeatChanged: if (_loaded) Backend.prefSet(category, "keyRepeat", keyRepeat)
        onKeyDelayChanged: if (_loaded) Backend.prefSet(category, "keyDelay", keyDelay)
        onFnKeyChanged: if (_loaded) Backend.prefSet(category, "fnKey", fnKey)
        onKeyboardNavigationChanged: if (_loaded) Backend.prefSet(category, "keyboardNavigation", keyboardNavigation)
        onDictationChanged: if (_loaded) Backend.prefSet(category, "dictation", dictation)
        onMouseTrackingChanged: if (_loaded) Backend.prefSet(category, "mouseTracking", mouseTracking)
        onMouseNaturalChanged: if (_loaded) Backend.prefSet(category, "mouseNatural", mouseNatural)
        onMouseSecondaryChanged: if (_loaded) Backend.prefSet(category, "mouseSecondary", mouseSecondary)
        onMouseDoubleChanged: if (_loaded) Backend.prefSet(category, "mouseDouble", mouseDouble)
        onMouseScrollChanged: if (_loaded) Backend.prefSet(category, "mouseScroll", mouseScroll)
        onDefaultPrinterChanged: if (_loaded) Backend.prefSet(category, "defaultPrinter", defaultPrinter)
        onDefaultPaperChanged: if (_loaded) Backend.prefSet(category, "defaultPaper", defaultPaper)
    }

    component Picker: Rectangle {
        id: pk
        property var options: []
        property string value: ""
        signal picked(string v)
        implicitWidth: pkText.implicitWidth + 34; implicitHeight: 28
        radius: 14; color: Theme.capsule
        border.color: Theme.hairline; border.width: 1
        Text { id: pkText; anchors.centerIn: parent
               anchors.horizontalCenterOffset: -6
               text: pk.value; color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
        GlassIcon { anchors.right: parent.right; anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    name: "chevron-down"; width: 11; height: 11
                    color: Theme.muted }
        MouseArea { anchors.fill: parent
            onClicked: {
                var i = pk.options.indexOf(pk.value)
                pk.picked(pk.options[(i + 1) % pk.options.length])
            } }
    }

    Column { id: col; anchors.left: parent.left; anchors.right: parent.right
             anchors.leftMargin: 28; anchors.rightMargin: 28
             y: 6; spacing: 22

        // --- Network -------------------------------------------------
        Column { visible: root.pane === "Network"
                 width: parent.width; spacing: 22
            GroupedSection { title: qsTr("Interfaces")
                Repeater { model: Backend.networkInterfaces
                    delegate: SettingsRow { id: iface
                        required property var modelData
                        label: iface.modelData.kind
                        detail: iface.modelData.name + " · "
                                + (iface.modelData.state.length > 0
                                   ? iface.modelData.state : qsTr("unknown"))
                        Rectangle { width: 8; height: 8; radius: 4
                            anchors.verticalCenter: parent.verticalCenter
                            color: iface.modelData.state === "up"
                                   ? "#34c759" : Theme.danger } } } }
            GroupedSection { title: qsTr("Security")
                SettingsRow { label: qsTr("Firewall")
                    detail: Backend.firewallStatus }
                SettingsRow { label: qsTr("VPN")
                    detail: qsTr("No VPN configured"); last: true
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } } } }

        // --- Energy --------------------------------------------------
        Column { visible: root.pane === "Energy"
                 width: parent.width; spacing: 22
            GroupedSection { title: qsTr("Power")
                SettingsRow { label: qsTr("Battery")
                    detail: Backend.energyStatus }
                SettingsRow { label: qsTr("CPU governor")
                    detail: Backend.cpuGovernor }
                SettingsRow { label: qsTr("Uptime")
                    detail: Backend.uptime; last: true } }
            GroupedSection { title: qsTr("Energy Saver")
                SettingsRow { label: qsTr("Low Power Mode")
                    detail: qsTr("Needs a power-profiles backend — not available yet")
                    GlassToggle { on: false; opacity: 0.4
                        onToggled: {} } }
                SettingsRow { label: qsTr("Prevent sleep on power adapter")
                    detail: qsTr("Needs a logind idle-inhibit backend — not available yet")
                    last: true
                    GlassToggle { on: false; opacity: 0.4
                        onToggled: {} } } } }

        // --- Menu Bar ------------------------------------------------
        Column { visible: root.pane === "Menu Bar"
                 width: parent.width; spacing: 22
            GroupedSection { title: qsTr("Menu Bar")
                SettingsRow { label: qsTr("Automatically hide and show")
                    Picker { options: ["Never", "In Full Screen", "Always"]
                             value: prefs.menuAutoHide
                             onPicked: v => prefs.menuAutoHide = v } }
                SettingsRow { label: qsTr("Show menu bar background")
                    GlassToggle { on: prefs.menuBackground
                        onToggled: v => prefs.menuBackground = v } }
                SettingsRow { label: qsTr("Recent documents, applications and servers")
                    last: true
                    Picker { options: ["0", "5", "10", "20"]
                             value: prefs.menuRecent
                             onPicked: v => prefs.menuRecent = v } } }
            GroupedSection { title: qsTr("Clock")
                SettingsRow { label: qsTr("Show seconds")
                    detail: qsTr("Saved preference; shell clock integration pending")
                    last: true
                    GlassToggle { on: prefs.menuClockSeconds
                        onToggled: v => prefs.menuClockSeconds = v } } }
            GroupedSection { title: qsTr("Controls")
                SettingsRow { label: qsTr("Wi-Fi")
                    GlassToggle { on: prefs.ctrlWifi
                        onToggled: v => prefs.ctrlWifi = v } }
                SettingsRow { label: qsTr("Bluetooth")
                    GlassToggle { on: prefs.ctrlBluetooth
                        onToggled: v => prefs.ctrlBluetooth = v } }
                SettingsRow { label: qsTr("Sound")
                    GlassToggle { on: prefs.ctrlSound
                        onToggled: v => prefs.ctrlSound = v } }
                SettingsRow { label: qsTr("Battery")
                    GlassToggle { on: prefs.ctrlBattery
                        onToggled: v => prefs.ctrlBattery = v } }
                SettingsRow { label: qsTr("Show when active")
                    Picker { options: ["Always", "When Active", "Never"]
                             value: prefs.showWhenActive
                             onPicked: v => prefs.showWhenActive = v } }
                SettingsRow { label: qsTr("Reset controls")
                    detail: qsTr("Restore the default menu bar controls")
                    last: true
                    GlassButton { label: qsTr("Reset")
                        onClicked: { prefs.ctrlWifi = true
                                     prefs.ctrlBluetooth = true
                                     prefs.ctrlSound = true
                                     prefs.ctrlBattery = true
                                     prefs.showWhenActive = "Always" } } } } }

        // --- Desktop & Dock ------------------------------------------
        Column { visible: root.pane === "Desktop & Dock"
                 width: parent.width; spacing: 22
            GroupedSection { title: qsTr("Dock")
                SettingsRow { label: qsTr("Size")
                    GlassSlider { from: 0; to: 1; value: prefs.dockSize
                        onMoved: v => prefs.dockSize = v } }
                SettingsRow { label: qsTr("Magnification")
                    GlassToggle { on: prefs.dockMagnify
                        onToggled: v => prefs.dockMagnify = v } }
                SettingsRow { label: qsTr("Magnification amount")
                    GlassSlider { from: 0; to: 1; value: prefs.dockMag
                        onMoved: v => prefs.dockMag = v } }
                SettingsRow { label: qsTr("Position on screen")
                    Picker { options: ["bottom", "left", "right"]
                             value: prefs.dockPosition
                             onPicked: v => prefs.dockPosition = v } }
                SettingsRow { label: qsTr("Minimise animation")
                    Picker { options: ["Genie", "Scale"]
                             value: prefs.dockAnimation
                             onPicked: v => prefs.dockAnimation = v } }
                SettingsRow { label: qsTr("Double-click window title bar")
                    Picker { options: ["Zoom", "Minimise", "Do Nothing"]
                             value: prefs.dockDoubleClick
                             onPicked: v => prefs.dockDoubleClick = v } }
                SettingsRow { label: qsTr("Automatically hide and show the Dock")
                    detail: qsTr("Saved preferences; shell integration pending")
                    last: true
                    GlassToggle { on: prefs.dockAutoHide
                        onToggled: v => prefs.dockAutoHide = v } } }
            GroupedSection { title: qsTr("Stage Manager & Widgets")
                SettingsRow { label: qsTr("Stage Manager")
                    GlassToggle { on: prefs.stageManager
                        onToggled: v => prefs.stageManager = v } }
                SettingsRow { label: qsTr("Widgets on desktop")
                    last: true
                    GlassToggle { on: prefs.widgetsOnDesktop
                        onToggled: v => prefs.widgetsOnDesktop = v } } }
            GroupedSection { title: qsTr("Windows")
                SettingsRow { label: qsTr("Default web browser")
                    detail: Backend.defaultBrowser }
                SettingsRow { label: qsTr("Tile windows by dragging to screen edges")
                    GlassToggle { on: prefs.tiling
                        onToggled: v => prefs.tiling = v } }
                SettingsRow { label: qsTr("Tiled windows have margins")
                    last: true
                    GlassToggle { on: prefs.tilingMargins
                        onToggled: v => prefs.tilingMargins = v } } }
            GroupedSection { title: qsTr("Mission Control")
                SettingsRow { label: qsTr("Group windows by application")
                    GlassToggle { on: prefs.mcGroupWindows
                        onToggled: v => prefs.mcGroupWindows = v } }
                SettingsRow { label: qsTr("Displays have separate Spaces")
                    GlassToggle { on: prefs.mcSeparateSpaces
                        onToggled: v => prefs.mcSeparateSpaces = v } }
                SettingsRow { label: qsTr("Automatically rearrange Spaces based on most recent use")
                    GlassToggle { on: prefs.mcAutoRearrange
                        onToggled: v => prefs.mcAutoRearrange = v } }
                SettingsRow { label: qsTr("When switching to an application, switch to a Space with open windows")
                    last: true
                    GlassToggle { on: prefs.mcSwitchAppSpace
                        onToggled: v => prefs.mcSwitchAppSpace = v } } }
            GroupedSection { title: qsTr("Shortcuts & Hot Corners")
                SettingsRow { label: qsTr("Mission Control shortcut")
                    detail: qsTr("Saved preference; shell integration pending")
                    Picker { options: ["Ctrl+Up", "F3", "Off"]
                             value: "Ctrl+Up"; onPicked: v => {} } }
                SettingsRow { label: qsTr("Top-left corner")
                    Picker { options: ["Mission Control", "Search", "Desktop",
                                       "Lock Screen", "Off"]
                             value: prefs.hotCornerTL
                             onPicked: v => prefs.hotCornerTL = v } }
                SettingsRow { label: qsTr("Top-right corner")
                    Picker { options: ["Mission Control", "Search", "Desktop",
                                       "Lock Screen", "Off"]
                             value: prefs.hotCornerTR
                             onPicked: v => prefs.hotCornerTR = v } }
                SettingsRow { label: qsTr("Bottom-left corner")
                    Picker { options: ["Mission Control", "Search", "Desktop",
                                       "Lock Screen", "Off"]
                             value: prefs.hotCornerBL
                             onPicked: v => prefs.hotCornerBL = v } }
                SettingsRow { label: qsTr("Bottom-right corner"); last: true
                    Picker { options: ["Mission Control", "Search", "Desktop",
                                       "Lock Screen", "Off"]
                             value: prefs.hotCornerBR
                             onPicked: v => prefs.hotCornerBR = v } } }
            GroupedSection { title: qsTr("Desktop")
                SettingsRow { label: qsTr("Desktop icons")
                    detail: qsTr("Clean desktop by default; files live in Files")
                    last: true } } }

        // --- Search (Glass Search) -----------------------------------
        Column { visible: root.pane === "Search"
                 width: parent.width; spacing: 22
            Row { spacing: 16
                Rectangle { width: 56; height: 56; radius: 14
                    anchors.verticalCenter: parent.verticalCenter
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#7d5cff" }
                        GradientStop { position: 1; color: "#5e5ce6" } }
                    border.color: Qt.rgba(1,1,1,0.28); border.width: 1
                    GlassIcon { anchors.centerIn: parent; name: "search"
                                width: 28; height: 28; color: "white" } }
                Column { anchors.verticalCenter: parent.verticalCenter
                         spacing: 2
                    Text { text: qsTr("Search"); color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.title2
                           font.weight: Font.DemiBold }
                    Text { text: qsTr("Apps, files, actions and clipboard")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize } } }
            GroupedSection { title: qsTr("Suggestions")
                SettingsRow { label: qsTr("Show related content")
                    GlassToggle { on: prefs.searchRelated
                        onToggled: v => prefs.searchRelated = v } }
                SettingsRow { label: qsTr("Show search history")
                    GlassToggle { on: prefs.searchHistory
                        onToggled: v => prefs.searchHistory = v } }
                SettingsRow { label: qsTr("Help improve Search")
                    detail: qsTr("Off by default; nothing leaves this computer")
                    last: true
                    GlassToggle { on: prefs.searchImprove
                        onToggled: v => prefs.searchImprove = v } } }
            GroupedSection { title: qsTr("Results From")
                SettingsRow { label: qsTr("Applications")
                    GlassToggle { on: prefs.spotlightApps
                        onToggled: v => prefs.spotlightApps = v } }
                SettingsRow { label: qsTr("Files and folders")
                    GlassToggle { on: prefs.spotlightFiles
                        onToggled: v => prefs.spotlightFiles = v } }
                SettingsRow { label: qsTr("System settings")
                    GlassToggle { on: true; onToggled: v => {} } }
                SettingsRow { label: qsTr("Clipboard history")
                    detail: qsTr("Saved preferences; shell search integration pending")
                    last: true
                    GlassToggle { on: prefs.searchClipboard
                        onToggled: v => prefs.searchClipboard = v } } }
            GroupedSection { title: qsTr("Search Privacy")
                SettingsRow { label: qsTr("Private folders")
                    detail: qsTr("Excluded folders are never indexed")
                    last: true
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } } } }

        // --- Wallpaper -----------------------------------------------
        Column { visible: root.pane === "Wallpaper"
                 width: parent.width; spacing: 22
            Flow { width: parent.width; spacing: 16
                Repeater { model: [
                        { name: "First Light", a: "#2b3a67", b: "#c8a2c8" },
                        { name: "Abyss", a: "#062a33", b: "#1d7a8c" },
                        { name: "Graphite", a: "#1c1c20", b: "#6e6e73" },
                        { name: "Aurora Glass", a: "#2a1a5e", b: "#3ddc97" },
                        { name: "Ember", a: "#3a1408", b: "#e86a4a" },
                        { name: "Glacier", a: "#a8d8ea", b: "#e8f6fb" } ]
                    delegate: Column { id: wp
                        required property var modelData
                        spacing: 6
                        Rectangle { width: 172; height: 104; radius: 12
                            clip: true
                            gradient: Gradient {
                                GradientStop { position: 0
                                               color: wp.modelData.a }
                                GradientStop { position: 1
                                               color: wp.modelData.b } }
                            border.color: prefs.wallpaper === wp.modelData.name
                                          ? Theme.accent : Theme.hairline
                            border.width: prefs.wallpaper === wp.modelData.name
                                          ? 2 : 1
                            Rectangle { anchors.bottom: parent.bottom
                                anchors.bottomMargin: 10
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 84; height: 20; radius: 10
                                color: Qt.rgba(1,1,1,0.28)
                                border.color: Qt.rgba(1,1,1,0.4)
                                border.width: 1 }
                            MouseArea { anchors.fill: parent
                                onClicked: prefs.wallpaper = wp.modelData.name } }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                            text: wp.modelData.name; color: Theme.text
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                            font.weight: prefs.wallpaper === wp.modelData.name
                                         ? Font.DemiBold : Font.Normal } } } }
            GroupedSection {
                SettingsRow { label: qsTr("Fill")
                    Picker { options: ["Fill Screen", "Fit to Screen",
                                       "Stretch", "Centre"]
                             value: prefs.wallpaperFill
                             onPicked: v => prefs.wallpaperFill = v } }
                SettingsRow { label: qsTr("Show on all Spaces")
                    GlassToggle { on: prefs.wallpaperAllSpaces
                        onToggled: v => prefs.wallpaperAllSpaces = v } }
                SettingsRow { label: qsTr("Screen Saver")
                    detail: qsTr("Not available yet")
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } }
                SettingsRow { label: qsTr("Clock Appearance")
                    detail: qsTr("Lock screen clock style"); last: true
                    Picker { options: ["Glass", "Solid", "Outline"]
                             value: prefs.clockAppearance
                             onPicked: v => prefs.clockAppearance = v } } }
            GroupedSection { title: qsTr("Collections")
                Repeater { model: ["Dynamic Wallpapers", "Your Photos",
                                   "Landscape", "Cityscape", "Underwater",
                                   "Earth", "Glass", "Shuffle Aerials",
                                   "Pictures Folder", "Colours"]
                    SettingsRow { required property string modelData
                        required property int index
                        label: modelData
                        detail: modelData === "Glass"
                                ? qsTr("6 wallpapers shown above")
                                : qsTr("Not available yet")
                        last: index === 9
                        GlassIcon { name: "chevron-right"; width: 13
                                    height: 13; color: Theme.muted } } } }
            Text { width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   text: qsTr("Original Glass wallpapers, dark and light pairs. Selection is saved; shell wallpaper integration is pending.") } } 
        // --- Notifications -------------------------------------------
        Column { visible: root.pane === "Notifications"
                 width: parent.width; spacing: 22
            property string appPage: ""
            id: notifCol
            Column { visible: notifCol.appPage.length === 0
                     width: parent.width; spacing: 22
                Row { spacing: 16
                    Rectangle { width: 56; height: 56; radius: 14
                        anchors.verticalCenter: parent.verticalCenter
                        gradient: Gradient {
                            GradientStop { position: 0; color: "#ff6b6b" }
                            GradientStop { position: 1; color: "#d92d20" } }
                        border.color: Qt.rgba(1,1,1,0.28); border.width: 1
                        GlassIcon { anchors.centerIn: parent; name: "bell"
                                    width: 28; height: 28; color: "white" } }
                    Column { anchors.verticalCenter: parent.verticalCenter
                             spacing: 2
                        Text { text: qsTr("Notifications"); color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.title2
                               font.weight: Font.DemiBold }
                        Text { text: qsTr("Alerts, banners and app notifications")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.fontSize } } }
                GroupedSection { title: qsTr("Show previews")
                    SettingsRow { label: qsTr("Show previews")
                        last: true
                        Picker { options: ["When unlocked", "Always", "Never"]
                                 value: prefs.notifPreviews
                                 onPicked: v => prefs.notifPreviews = v } } }
                GroupedSection { title: qsTr("Allow notifications")
                    SettingsRow { label: qsTr("When the display is sleeping")
                        GlassToggle { on: prefs.notifSleeping
                            onToggled: v => prefs.notifSleeping = v } }
                    SettingsRow { label: qsTr("When the screen is locked")
                        GlassToggle { on: prefs.notifLocked
                            onToggled: v => prefs.notifLocked = v } }
                    SettingsRow { label: qsTr("When mirroring or sharing the display")
                        detail: qsTr("Saved preferences; notification daemon integration pending")
                        last: true
                        GlassToggle { on: prefs.notifMirroring
                            onToggled: v => prefs.notifMirroring = v } } }
                GroupedSection { title: qsTr("Application Notifications")
                    Repeater { model: ["Files", "Calendar", "Reminders",
                                       "Music", "Photos", "Store"]
                        SettingsRow { id: notifRow
                            required property string modelData
                            required property int index
                            label: modelData
                            detail: qsTr("Banners, Sounds")
                            last: index === 5
                            GlassIcon { name: "chevron-right"; width: 13
                                        height: 13; color: Theme.muted }
                            MouseArea { anchors.fill: parent
                                onClicked: notifCol.appPage = notifRow.modelData } } } } }
            // Per-app page — same layout for every app.
            Column { visible: notifCol.appPage.length > 0
                     width: parent.width; spacing: 22
                Row { spacing: 10
                    GlassButton { label: qsTr("‹ Notifications")
                        onClicked: notifCol.appPage = "" }
                    Text { text: notifCol.appPage; color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.title2
                           font.weight: Font.DemiBold
                           anchors.verticalCenter: parent.verticalCenter } }
                GroupedSection {
                    SettingsRow { label: qsTr("Allow notifications")
                        last: true
                        GlassToggle { on: prefs.notifAppAllow
                            onToggled: v => prefs.notifAppAllow = v } } }
                GroupedSection { title: qsTr("Show on")
                    SettingsRow { label: qsTr("Desktop")
                        GlassToggle { on: true; onToggled: v => {} } }
                    SettingsRow { label: qsTr("Notification Centre")
                        GlassToggle { on: true; onToggled: v => {} } }
                    SettingsRow { label: qsTr("Lock Screen"); last: true
                        GlassToggle { on: prefs.notifLocked
                            onToggled: v => prefs.notifLocked = v } } }
                GroupedSection { title: qsTr("Alert style")
                    SettingsRow { label: qsTr("Temporary")
                        detail: qsTr("Banners disappear automatically")
                        Text { text: prefs.notifAlertStyle === "Temporary" ? "✓" : ""
                               color: Theme.accent; font.family: Theme.font
                               font.pixelSize: Theme.fontSize }
                        MouseArea { anchors.fill: parent
                            onClicked: prefs.notifAlertStyle = "Temporary" } }
                    SettingsRow { label: qsTr("Persistent"); last: true
                        detail: qsTr("Banners stay until dismissed")
                        Text { text: prefs.notifAlertStyle === "Persistent" ? "✓" : ""
                               color: Theme.accent; font.family: Theme.font
                               font.pixelSize: Theme.fontSize }
                        MouseArea { anchors.fill: parent
                            onClicked: prefs.notifAlertStyle = "Persistent" } } }
                GroupedSection {
                    SettingsRow { label: qsTr("Time sensitive notifications")
                        GlassToggle { on: prefs.notifTimeSensitive
                            onToggled: v => prefs.notifTimeSensitive = v } }
                    SettingsRow { label: qsTr("Badge app icon")
                        GlassToggle { on: prefs.notifBadge
                            onToggled: v => prefs.notifBadge = v } }
                    SettingsRow { label: qsTr("Play sound for notifications")
                        last: true
                        GlassToggle { on: prefs.notifSound
                            onToggled: v => prefs.notifSound = v } } }
                GroupedSection {
                    SettingsRow { label: qsTr("Show previews")
                        Picker { options: ["When unlocked", "Always", "Never"]
                                 value: prefs.notifPreviews
                                 onPicked: v => prefs.notifPreviews = v } }
                    SettingsRow { label: qsTr("Notification grouping")
                        detail: qsTr("Saved preferences; daemon integration pending")
                        last: true
                        Picker { options: ["Automatic", "By app", "Off"]
                                 value: prefs.notifGrouping
                                 onPicked: v => prefs.notifGrouping = v } } } } }

        // --- Focus ----------------------------------------------------
        Column { visible: root.pane === "Focus"
                 width: parent.width; spacing: 22
            GroupedSection { title: qsTr("Focus")
                SettingsRow { label: qsTr("Do Not Disturb")
                    detail: qsTr("Silence notifications until turned off")
                    GlassToggle { on: prefs.focusDnd
                        onToggled: v => prefs.focusDnd = v } }
                SettingsRow { label: qsTr("Add Focus…"); last: true
                    detail: qsTr("Custom Focus modes are not available yet")
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } } }
            GroupedSection {
                SettingsRow { label: qsTr("Share across devices")
                    detail: qsTr("No paired devices")
                    GlassToggle { on: false; onToggled: v => {} } }
                SettingsRow { label: qsTr("Focus status")
                    detail: qsTr("Saved preference; shell integration pending")
                    last: true
                    GlassToggle { on: prefs.focusStatus
                        onToggled: v => prefs.focusStatus = v } } } }

        // --- Screen Time ----------------------------------------------
        Column { visible: root.pane === "Screen Time"
                 width: parent.width; spacing: 22
            Row { spacing: 16
                Rectangle { width: 56; height: 56; radius: 14
                    anchors.verticalCenter: parent.verticalCenter
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#64d2ff" }
                        GradientStop { position: 1; color: "#0a84ff" } }
                    border.color: Qt.rgba(1,1,1,0.28); border.width: 1
                    GlassIcon { anchors.centerIn: parent; name: "clock"
                                width: 28; height: 28; color: "white" } }
                Column { anchors.verticalCenter: parent.verticalCenter
                         spacing: 2
                    Text { text: qsTr("Screen Time"); color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.title2
                           font.weight: Font.DemiBold }
                    Text { text: qsTr("Usage, limits and restrictions")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize } } }
            GroupedSection {
                SettingsRow { label: qsTr("App Limits")
                    detail: qsTr("Not available yet")
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } }
                SettingsRow { label: qsTr("Communication")
                    detail: qsTr("Not available yet")
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } }
                SettingsRow { label: qsTr("Content & Privacy Restrictions")
                    detail: qsTr("Not available yet"); last: true
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } } }
            GroupedSection {
                SettingsRow { label: qsTr("Lock Screen Time settings")
                    detail: qsTr("Requires a passcode backend — not available yet")
                    last: true
                    GlassToggle { on: false; onToggled: v => {} } } } }

        // --- Lock Screen ----------------------------------------------
        Column { visible: root.pane === "Lock Screen"
                 width: parent.width; spacing: 22
            GroupedSection { title: qsTr("Display")
                SettingsRow { label: qsTr("Turn display off when inactive")
                    Picker { options: ["Never", "5 minutes", "10 minutes",
                                       "20 minutes", "1 hour"]
                             value: prefs.lockDisplayOff
                             onPicked: v => prefs.lockDisplayOff = v } }
                SettingsRow { label: qsTr("Require password after screen saver")
                    last: true
                    Picker { options: ["Immediately", "5 seconds",
                                       "1 minute", "5 minutes", "Never"]
                             value: prefs.lockRequirePassword
                             onPicked: v => prefs.lockRequirePassword = v } } }
            GroupedSection {
                SettingsRow { label: qsTr("Show user name and photo")
                    GlassToggle { on: prefs.lockShowUser
                        onToggled: v => prefs.lockShowUser = v } }
                SettingsRow { label: qsTr("Show password hints")
                    GlassToggle { on: prefs.lockShowHints
                        onToggled: v => prefs.lockShowHints = v } }
                SettingsRow { label: qsTr("Show a message when locked")
                    detail: qsTr("Saved preferences; lock screen integration pending")
                    last: true
                    GlassToggle { on: prefs.lockShowMessage
                        onToggled: v => prefs.lockShowMessage = v } } }
            GroupedSection { title: qsTr("Fast user switching")
                SettingsRow { label: qsTr("Show fast user switching menu")
                    Picker { options: ["Full name", "Account name", "Icon", "Off"]
                             value: prefs.lockSwitching
                             onPicked: v => prefs.lockSwitching = v } }
                SettingsRow { label: qsTr("Show the Sleep, Restart and Shut Down buttons")
                    last: true
                    GlassToggle { on: prefs.lockPowerButtons
                        onToggled: v => prefs.lockPowerButtons = v } } }
            GroupedSection {
                SettingsRow { label: qsTr("Accessibility Options…")
                    detail: qsTr("See the Accessibility pane"); last: true
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } } } }

        // --- Privacy --------------------------------------------------
        Column { visible: root.pane === "Privacy"
                 width: parent.width; spacing: 22
            property string catPage: ""
            id: privCol
            Column { visible: privCol.catPage.length === 0
                     width: parent.width; spacing: 22
                Row { spacing: 16
                    Rectangle { width: 56; height: 56; radius: 14
                        anchors.verticalCenter: parent.verticalCenter
                        gradient: Gradient {
                            GradientStop { position: 0; color: "#8e8e93" }
                            GradientStop { position: 1; color: "#48484a" } }
                        border.color: Qt.rgba(1,1,1,0.28); border.width: 1
                        GlassIcon { anchors.centerIn: parent; name: "lock"
                                    width: 28; height: 28; color: "white" } }
                    Column { anchors.verticalCenter: parent.verticalCenter
                             spacing: 2
                        Text { text: qsTr("Privacy & Security")
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.title2
                               font.weight: Font.DemiBold }
                        Text { text: qsTr("Control what apps can access")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.fontSize } } }
                GroupedSection { title: qsTr("Privacy")
                    Repeater { model: ["Location Services", "Calendars",
                                       "Contacts", "Files and Folders",
                                       "Full Disk Access", "Home",
                                       "Media & Apple Music", "Passkeys",
                                       "Photos"]
                        SettingsRow { id: privRow
                            required property string modelData
                            required property int index
                            label: modelData; detail: qsTr("None")
                            last: index === 8
                            GlassIcon { name: "chevron-right"; width: 13
                                        height: 13; color: Theme.muted }
                            MouseArea { anchors.fill: parent
                                onClicked: privCol.catPage = privRow.modelData } } } } }
            Column { visible: privCol.catPage.length > 0
                     width: parent.width; spacing: 22
                Row { spacing: 10
                    GlassButton { label: qsTr("‹ Privacy")
                        onClicked: privCol.catPage = "" }
                    Text { text: privCol.catPage; color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.title2
                           font.weight: Font.DemiBold
                           anchors.verticalCenter: parent.verticalCenter } }
                EmptyState { icon: "lock"
                    title: qsTr("No apps have requested access")
                    detail: qsTr("Apps that ask for %1 will appear here. Nothing has access right now.").arg(privCol.catPage) } } }

        // --- Users ----------------------------------------------------
        Column { visible: root.pane === "Users"
                 width: parent.width; spacing: 22
            id: usersCol
            property bool pwSheet: false
            GroupedSection { title: qsTr("Current User")
                SettingsRow { label: Backend.userName
                    detail: qsTr("Administrator · %1").arg(Backend.homePath)
                    last: true
                    GlassButton { label: qsTr("Change Password…")
                        onClicked: usersCol.pwSheet = true } } }
            // Login password change sheet (honest: backend pending).
            Rectangle { visible: usersCol.pwSheet
                width: parent.width; radius: 18
                height: pwCol.implicitHeight + 40
                color: Theme.dark ? Qt.rgba(0.16,0.16,0.18,0.92)
                                  : Qt.rgba(1,1,1,0.92)
                border.color: Theme.hairline; border.width: 1
                Column { id: pwCol; anchors.fill: parent
                         anchors.margins: 20; spacing: 12
                    Text { text: qsTr("Change Login Password")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3
                           font.weight: Font.DemiBold }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           text: qsTr("Requirements: at least 8 characters. Changing the login password needs the account backend, which is not wired yet — nothing will be changed.") }
                    Repeater { model: [qsTr("Old password"),
                                       qsTr("New password"),
                                       qsTr("Verify new password"),
                                       qsTr("Password hint (optional)")]
                        Row { id: pwRow
                              required property string modelData
                              required property int index
                              spacing: 12; width: pwCol.width
                            Text { text: pwRow.modelData; color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   width: 170
                                   anchors.verticalCenter: parent.verticalCenter }
                            Rectangle { width: 260; height: 28; radius: 8
                                anchors.verticalCenter: parent.verticalCenter
                                color: Theme.dark ? Qt.rgba(1,1,1,0.08)
                                                  : Qt.rgba(0,0,0,0.05)
                                border.color: Theme.hairline; border.width: 1
                                TextInput { anchors.fill: parent
                                    anchors.margins: 8
                                    echoMode: pwRow.index === 3 ? TextInput.Normal
                                                          : TextInput.Password
                                    color: Theme.text; font.family: Theme.font
                                    font.pixelSize: Theme.fontSize
                                    clip: true } } } }
                    Row { spacing: 10; anchors.right: parent.right
                        GlassButton { label: qsTr("Cancel")
                            onClicked: usersCol.pwSheet = false }
                        GlassButton { label: qsTr("Change"); primary: true
                            onClicked: usersCol.pwSheet = false } } } } }
    
        // --- Internet Accounts ----------------------------------------
        Column { visible: root.pane === "Internet Accounts"
                 width: parent.width; spacing: 22
            EmptyState { icon: "globe"
                title: qsTr("No accounts")
                detail: qsTr("Add an account to use mail, calendar and contacts across Glass apps. Account sign-in is not available yet.") }
            Row { anchors.horizontalCenter: parent.horizontalCenter
                GlassButton { label: qsTr("Add Account…"); primary: true
                    onClicked: {} } } }

        // --- Keyboard -------------------------------------------------
        Column { visible: root.pane === "Keyboard"
                 width: parent.width; spacing: 22
            GroupedSection {
                SettingsRow { label: qsTr("Key repeat rate")
                    detail: qsTr("Saved preference; input backend pending")
                    GlassSlider { from: 0; to: 1; value: prefs.keyRepeat
                        onMoved: prefs.keyRepeat = value } }
                SettingsRow { label: qsTr("Delay until repeat")
                    GlassSlider { from: 0; to: 1; value: prefs.keyDelay
                        onMoved: prefs.keyDelay = value } }
                SettingsRow { label: qsTr("Press fn key to")
                    Picker { options: ["Show Emoji & Symbols", "Change Input Source",
                                       "Start Dictation", "Do Nothing"]
                             value: prefs.fnKey
                             onPicked: v => prefs.fnKey = v } }
                SettingsRow { label: qsTr("Keyboard navigation")
                    detail: qsTr("Move focus between controls with Tab")
                    last: true
                    GlassToggle { on: prefs.keyboardNavigation
                        onToggled: v => prefs.keyboardNavigation = v } } }
            GroupedSection {
                SettingsRow { label: qsTr("Keyboard Shortcuts…")
                    detail: qsTr("Not available yet")
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } }
                SettingsRow { label: qsTr("Input Sources")
                    detail: qsTr("English (India)")
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } }
                SettingsRow { label: qsTr("Text Replacements…")
                    detail: qsTr("Not available yet"); last: true
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } } }
            GroupedSection { title: qsTr("Dictation")
                SettingsRow { label: qsTr("Dictation")
                    GlassToggle { on: prefs.dictation
                        onToggled: v => prefs.dictation = v } }
                SettingsRow { label: qsTr("Language")
                    detail: qsTr("English (India)")
                    GlassButton { label: qsTr("Change…"); onClicked: {} } }
                SettingsRow { label: qsTr("Microphone")
                    detail: qsTr("System default")
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } }
                SettingsRow { label: qsTr("Shortcut")
                    detail: qsTr("Press fn twice"); last: true
                    GlassButton { label: qsTr("Set Up…"); onClicked: {} } } } }

        // --- Mouse ----------------------------------------------------
        Column { visible: root.pane === "Mouse"
                 width: parent.width; spacing: 22
            GroupedSection {
                SettingsRow { label: qsTr("Tracking speed")
                    detail: qsTr("Saved preference; input backend pending")
                    GlassSlider { from: 0; to: 1; value: prefs.mouseTracking
                        onMoved: prefs.mouseTracking = value } }
                SettingsRow { label: qsTr("Natural scrolling")
                    GlassToggle { on: prefs.mouseNatural
                        onToggled: v => prefs.mouseNatural = v } }
                SettingsRow { label: qsTr("Secondary click")
                    Picker { options: ["Click Right Side", "Click Left Side", "Off"]
                             value: prefs.mouseSecondary
                             onPicked: v => prefs.mouseSecondary = v } }
                SettingsRow { label: qsTr("Double-click speed")
                    GlassSlider { from: 0; to: 1; value: prefs.mouseDouble
                        onMoved: prefs.mouseDouble = value } }
                SettingsRow { label: qsTr("Scrolling speed"); last: true
                    GlassSlider { from: 0; to: 1; value: prefs.mouseScroll
                        onMoved: prefs.mouseScroll = value } } }
            GroupedSection {
                SettingsRow { label: qsTr("Advanced…")
                    detail: qsTr("Pointer acceleration and buttons")
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } }
                SettingsRow { label: qsTr("Set Up Bluetooth Mouse…")
                    detail: qsTr("See the Bluetooth pane"); last: true
                    GlassIcon { name: "chevron-right"; width: 13; height: 13
                                color: Theme.muted } } } }

        // --- Printers & Scanners --------------------------------------
        Column { visible: root.pane === "Printers & Scanners"
                 width: parent.width; spacing: 22
            GroupedSection {
                SettingsRow { label: qsTr("Default printer")
                    Picker { options: ["Last Printer Used", "None"]
                             value: prefs.defaultPrinter
                             onPicked: v => prefs.defaultPrinter = v } }
                SettingsRow { label: qsTr("Default paper size"); last: true
                    Picker { options: ["A4", "Letter", "Legal", "A5"]
                             value: prefs.defaultPaper
                             onPicked: v => prefs.defaultPaper = v } } }
            EmptyState { icon: "printer"
                title: qsTr("No printers")
                detail: qsTr("Printers and scanners on your network will appear here. Printing is not available yet.") }
            Row { anchors.horizontalCenter: parent.horizontalCenter
                GlassButton { label: qsTr("Add Printer, Scanner or Fax…")
                    primary: true; onClicked: {} } } }
    }
}
