pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassSettings
// Network / Energy / Menu Bar / Desktop & Dock / Spotlight /
// Wallpaper panes (Pratik refs Dec 18). Real data from Backend;
// preferences persist locally via QSettings. Where the shell does
// not consume a preference yet, the row says so — no fake effect.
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
            dockMagnify = Backend.prefGet(category, "dockMagnify", dockMagnify)
            dockAutoHide = Backend.prefGet(category, "dockAutoHide", dockAutoHide)
            menuClockSeconds = Backend.prefGet(category, "menuClockSeconds", menuClockSeconds)
            spotlightApps = Backend.prefGet(category, "spotlightApps", spotlightApps)
            spotlightFiles = Backend.prefGet(category, "spotlightFiles", spotlightFiles)
            wallpaper = Backend.prefGet(category, "wallpaper", wallpaper)
            menuAutoHide = Backend.prefGet(category, "menuAutoHide", menuAutoHide)
            menuBackground = Backend.prefGet(category, "menuBackground", menuBackground)
            menuRecent = Backend.prefGet(category, "menuRecent", menuRecent)
            ctrlWifi = Backend.prefGet(category, "ctrlWifi", ctrlWifi)
            ctrlBluetooth = Backend.prefGet(category, "ctrlBluetooth", ctrlBluetooth)
            ctrlSound = Backend.prefGet(category, "ctrlSound", ctrlSound)
            ctrlBattery = Backend.prefGet(category, "ctrlBattery", ctrlBattery)
            showWhenActive = Backend.prefGet(category, "showWhenActive", showWhenActive)
            dockSize = Backend.prefGet(category, "dockSize", dockSize)
            dockMag = Backend.prefGet(category, "dockMag", dockMag)
            dockAnimation = Backend.prefGet(category, "dockAnimation", dockAnimation)
            dockDoubleClick = Backend.prefGet(category, "dockDoubleClick", dockDoubleClick)
            stageManager = Backend.prefGet(category, "stageManager", stageManager)
            widgetsOnDesktop = Backend.prefGet(category, "widgetsOnDesktop", widgetsOnDesktop)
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
        onDockMagnifyChanged: if (_loaded) Backend.prefSet(category, "dockMagnify", dockMagnify)
        onDockAutoHideChanged: if (_loaded) Backend.prefSet(category, "dockAutoHide", dockAutoHide)
        onMenuClockSecondsChanged: if (_loaded) Backend.prefSet(category, "menuClockSeconds", menuClockSeconds)
        onSpotlightAppsChanged: if (_loaded) Backend.prefSet(category, "spotlightApps", spotlightApps)
        onSpotlightFilesChanged: if (_loaded) Backend.prefSet(category, "spotlightFiles", spotlightFiles)
        onWallpaperChanged: if (_loaded) Backend.prefSet(category, "wallpaper", wallpaper)
        onMenuAutoHideChanged: if (_loaded) Backend.prefSet(category, "menuAutoHide", menuAutoHide)
        onMenuBackgroundChanged: if (_loaded) Backend.prefSet(category, "menuBackground", menuBackground)
        onMenuRecentChanged: if (_loaded) Backend.prefSet(category, "menuRecent", menuRecent)
        onCtrlWifiChanged: if (_loaded) Backend.prefSet(category, "ctrlWifi", ctrlWifi)
        onCtrlBluetoothChanged: if (_loaded) Backend.prefSet(category, "ctrlBluetooth", ctrlBluetooth)
        onCtrlSoundChanged: if (_loaded) Backend.prefSet(category, "ctrlSound", ctrlSound)
        onCtrlBatteryChanged: if (_loaded) Backend.prefSet(category, "ctrlBattery", ctrlBattery)
        onShowWhenActiveChanged: if (_loaded) Backend.prefSet(category, "showWhenActive", showWhenActive)
        onDockSizeChanged: if (_loaded) Backend.prefSet(category, "dockSize", dockSize)
        onDockMagChanged: if (_loaded) Backend.prefSet(category, "dockMag", dockMag)
        onDockAnimationChanged: if (_loaded) Backend.prefSet(category, "dockAnimation", dockAnimation)
        onDockDoubleClickChanged: if (_loaded) Backend.prefSet(category, "dockDoubleClick", dockDoubleClick)
        onStageManagerChanged: if (_loaded) Backend.prefSet(category, "stageManager", stageManager)
        onWidgetsOnDesktopChanged: if (_loaded) Backend.prefSet(category, "widgetsOnDesktop", widgetsOnDesktop)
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
