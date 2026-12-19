import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Root: each child is a layer-shell Window configured in main.cpp by objectName.
Item {
    id: root
    Wallpaper { id: wallpaper }
    StageStrip { id: stageStripSurface }
    MenuBar { id: menuBar }
    Dock { id: dock }
    SearchOverlay {}
    Launcher {}
    ControlCentre {}
    NotificationCentre {}
    WidgetsPanel {}
    AccessibilityPanel {}
    BannerToasts {}
    LockScreen { id: lockScreen }
    // Stage strip cells (below) are click targets on a surface
    // that must never take keyboard focus (surfaces.h spec in
    // the StageStrip header), so their non-pointer routes
    // are Accessible press and dwell. DwellArea is the same
    // grammar as MenuBar's: rest 1.2 s to click, >8px move
    // restarts, leaving cancels, once per entry, a physical
    // press supersedes the pause, and nothing fires while
    // locked or after Stage is switched off mid-pause.
    component DwellArea: MouseArea {
        id: dwellArea
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        property bool dwellArmed: true
        signal dwellActivated()
        property real dwellProgress: 0
        property bool dwellDone: false
        property real dwellX: 0
        property real dwellY: 0
        NumberAnimation { id: dwellAnim; target: dwellArea
            property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
            onFinished: { dwellArea.dwellDone = true
                if (Theme.dwellControl && dwellArea.dwellArmed
                        && !ShellState.locked)
                    dwellArea.dwellActivated() } }
        function dwellStart(x, y) {
            dwellArea.dwellX = x; dwellArea.dwellY = y
            if (Theme.dwellControl && dwellArea.dwellArmed
                    && !dwellArea.dwellDone && !ShellState.locked)
                dwellAnim.restart()
        }
        function dwellCancel() {
            dwellAnim.stop(); dwellArea.dwellProgress = 0
            dwellArea.dwellDone = false
        }
        onDwellArmedChanged: if (!dwellArmed) dwellCancel()
        onPressed: { dwellAnim.stop(); dwellArea.dwellProgress = 0
                     dwellArea.dwellDone = true }
        Connections { target: ShellState
            function onLockedChanged() {
                if (ShellState.locked) dwellArea.dwellCancel() } }
        Connections { target: Theme
            function onDwellControlChanged() {
                if (!Theme.dwellControl) dwellArea.dwellCancel() } }
        HoverHandler {
            onHoveredChanged: {
                if (hovered)
                    dwellArea.dwellStart(point.position.x,
                                         point.position.y)
                else dwellArea.dwellCancel() }
            onPointChanged: {
                if (!hovered || dwellArea.dwellDone) return
                if (!dwellAnim.running
                        || Math.abs(point.position.x
                                    - dwellArea.dwellX) > 8
                        || Math.abs(point.position.y
                                    - dwellArea.dwellY) > 8)
                    dwellArea.dwellStart(point.position.x,
                                         point.position.y) } }
        Rectangle { height: 2; radius: 1; color: Theme.focusRing
            anchors.left: parent.left; anchors.leftMargin: 6
            anchors.bottom: parent.bottom; anchors.bottomMargin: 1
            width: Math.max(0, parent.width - 12)
                   * dwellArea.dwellProgress
            visible: dwellArea.dwellProgress > 0
                     && !dwellArea.dwellDone }
    }
    // Stage strip: its OWN layer surface above the wallpaper
    // (was inside the opaque fullscreen wallpaper surface, so
    // the KWin glass effect -- de81ed9 Stage kind, stem
    // "stage", rect-defined -- composited under the wallpaper
    // image and the strip could never refract). Direct child
    // of root like every surface, so main.cpp configure()
    // already scopes it "glass-stage" (the role string the
    // effect matches) with no QML-side registration. Inline
    // component, not StageStrip.qml: a new file needs a
    // shell/CMakeLists.txt QML_FILES entry (outside shell/qml
    // scope); extract verbatim once that lands.
    // C++ SPEC STILL NEEDED (not touched here): configure()
    // has no "stage" branch yet, so the generic fallback
    // (LayerOverlay, no anchors) applies interim -- opt-in
    // strip floats centred over apps and geometry cannot
    // classify it Stage. Backend: in configure() add
    //   name == "stage": setLayer(LayerBottom) [above
    //   wallpaper Background, below app windows/menubar/Dock],
    //   setAnchors({AnchorLeft}) [single-edge anchor centres
    //   it vertically; surface is 96 wide = 12 inset + 84
    //   strip, inside the effect's 64..99 Stage band at x=0],
    //   setExclusiveZone(-1) [centred on the full output;
    //   QML caps strip height at Screen.height-128].
    // And surfaces.h keyboardModeFor: "stage" -> None (never
    // steal keys on click; Accessible press + dwell are the
    // non-pointer routes). No show() change: visible below
    // drives mapping like the panels.
    component StageStrip: Window {
        id: win
        objectName: "stage"
        // Mapped through the exit fade, unmapped once it lands;
        // locked keeps it mapped but transparent under the lock
        // surface (strip opacity gates on !locked below).
        visible: win.stageOn || stageStrip.opacity > 0.01
        color: "transparent"; flags: Qt.FramelessWindowHint
        width: 96 // 12 left inset + 84 strip (see header)
        // Floor 160: the effect's Stage geometry needs h>=160;
        // a short strip centres inside the taller surface and
        // its rect publishes at that surface-local offset.
        height: Math.max(160, stageStrip.height)
        // Settings > Desktop & Dock > Stage + Show recent apps /
        // items / widgets in Stage (shared customize/*, live).
        // It is a recent-apps strip, not window grouping, and
        // the Settings rows say exactly that.
        property bool stageOn: false
        property bool stageRecent: true
        property bool stageItems: false
        property bool stageWidgets: false
        readonly property var stageRecents: {
            // Stage off (the default): don't walk the Dock list
            // on every dock change for a strip not on screen.
            if (!win.stageOn) return []
            var out = [], list = Apps.dock
            for (var i = 0; i < list.length; ++i)
                if (list[i].recent === true) out.push(list[i])
            return out }
        property string stageClock: ""
        function prefBool(key, fallback) {
            var v = ShellPrefs.sharedGet("customize/" + key, "")
            if (v === "" || v === undefined || v === null)
                return fallback
            return v === true || v === "true" || v === 1 || v === "1"
        }
        function refresh() {
            win.stageOn = win.prefBool(
                "desktop-dock-stage-manager", false)
            win.stageRecent = win.prefBool(
                "desktop-dock-show-recent-apps-in-stage-manager",
                true)
            win.stageItems = win.prefBool(
                "desktop-dock-show-items-in-stage-manager", false)
            win.stageWidgets = win.prefBool(
                "desktop-dock-show-widgets-in-stage-manager", false)
            if (win.stageOn) Apps.refreshRunning()
        }
        Component.onCompleted: win.refresh()
        Connections { target: ShellPrefs
                      function onSharedPrefsChanged() {
                          win.refresh() } }
        // Stage glass rect, SURFACE-LOCAL now that the strip is
        // its own surface: mapToItem(null) inside this window is
        // the 96-wide strip surface, not the fullscreen wallpaper
        // (whose local rects the effect's fit filter rejected, so
        // the strip could not refract). Published under its own
        // stem with claimIdentity false -- Stage coexists with
        // the top-right overlays and must never steal their
        // identity marker -- and tracked through the entrance/
        // exit spring and height changes (Theme.rectTrackMs
        // grammar), releasing with an empty publish once the
        // exit fade is actually done.
        function publishStageRects() {
            if (!win.stageOn && stageStrip.opacity <= 0.01) return
            var p = stageStrip.mapToItem(null, 0, 0)
            var q = stageStrip.mapToItem(null, stageStrip.width,
                                         stageStrip.height)
            ShellPrefs.publishGlassRects("stage",
                [[p.x, p.y, q.x - p.x, q.y - p.y,
                  stageStrip.radius * (q.x - p.x)
                  / stageStrip.width]], false)
        }
        property int stageRectTicks: 0
        function trackStageRects() {
            win.stageRectTicks = Theme.rectTrackTicks
            stageRectTimer.restart() }
        Timer { id: stageRectTimer; interval: Theme.rectTrackMs
                repeat: true
                onTriggered: { win.publishStageRects()
                               if (--win.stageRectTicks <= 0) { stop()
                                   if (!win.stageOn
                                           || ShellState.locked)
                                       ShellPrefs.publishGlassRects(
                                           "stage", [], false) } } }
        onStageOnChanged: { win.publishStageRects()
                            win.trackStageRects() }
        Connections { target: ShellState
                      function onLockedChanged() {
                          win.trackStageRects() } }
        // Stage strip (see stageOn above): recent apps launch on
        // click, items open Downloads/Trash, the widget card shows
        // the real clock/battery and opens the Widgets panel.
        // Sections appear only while their Settings check is on;
        // with every section off the strip says so instead of
        // vanishing while Stage itself is on.
        // Minute-aligned: hh:mm changes once a minute, so wake on
        // the boundary instead of polling every 20 s (3x the wakeups
        // for the same text, and up to 20 s late at the flip).
        Timer { id: stageClockTimer; repeat: true
                running: win.stageOn && win.stageWidgets && !ShellState.locked
                triggeredOnStart: true
                onTriggered: { var now = new Date()
                               win.stageClock = Qt.formatDateTime(
                                   now, "hh:mm")
                               interval = 60000
                                   - (now.getSeconds() * 1000
                                      + now.getMilliseconds()) + 50 } }
        Rectangle { id: stageStrip
            // Entrance/exit: slide+scale from the left edge with
            // the panel spring grammar; visible through the exit
            // (visible: stageOn cut the fade-out dead) and hidden
            // while locked, so recent apps never sit under the
            // lock surface waiting to reappear.
            visible: win.stageOn || opacity > 0.01
            anchors.left: parent.left; anchors.leftMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            width: 84; radius: Theme.windowRadius
            // Cap by the desktop height (menu bar + Dock reserve):
            // a long recents list centred itself off both screen
            // edges with the end cells unreachable. The column
            // scrolls inside the cap.
            height: Math.min(stageCol.implicitHeight + 24,
                             Math.max(180, (Screen.height > 0 ? Screen.height : 1000) - 128))
            Behavior on height { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.25 } }
            onHeightChanged: win.trackStageRects()
            onYChanged: win.trackStageRects()
            color: Theme.glassStrong
            border.color: Theme.hairline; border.width: 1
            opacity: win.stageOn && !ShellState.locked ? 1 : 0
            scale: win.stageOn && !ShellState.locked ? 1 : 0.96
            transformOrigin: Item.Left
            transform: Translate {
                x: win.stageOn && !ShellState.locked ? 0 : -18
                Behavior on x { enabled: !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springPanel
                    damping: Theme.springDamping; epsilon: 0.1 } } }
            Behavior on opacity { NumberAnimation {
                duration: Theme.reduceMotion ? 0
                    : win.stageOn ? Theme.panelInMs : Theme.panelOutMs
                easing.type: Easing.OutCubic } }
            Behavior on scale { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.002 } }
            Flickable { id: stageFlick; anchors.fill: parent
                anchors.margins: 12; clip: true
                boundsBehavior: Flickable.StopAtBounds
                contentHeight: stageCol.implicitHeight
            Column { id: stageCol
                width: stageFlick.width
                spacing: 10
                Text { width: parent.width; text: qsTr("Stage")
                       Accessible.role: Accessible.StaticText
                       Accessible.name: text
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.caption; font.bold: true
                       horizontalAlignment: Text.AlignHCenter }
                Text { width: parent.width
                       visible: !win.stageRecent && !win.stageItems
                                && !win.stageWidgets
                       text: qsTr("Nothing shown — turn on recent apps, items or widgets in Settings.")
                       wrapMode: Text.WordWrap
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.caption
                       horizontalAlignment: Text.AlignHCenter }
                Column { width: parent.width; spacing: 8
                    visible: win.stageRecent
                    Text { width: parent.width
                           visible: win.stageRecents.length === 0
                           text: qsTr("No recent apps yet")
                           wrapMode: Text.WordWrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.caption
                           horizontalAlignment: Text.AlignHCenter }
                    Repeater { model: win.stageRecents
                        delegate: Item { id: stageApp
                            required property var modelData
                            width: stageCol.width
                            height: stageAppCol.implicitHeight
                            Column { id: stageAppCol
                                anchors.fill: parent; spacing: 2
                                Item { width: 40; height: 40
                                    anchors.horizontalCenter:
                                        parent.horizontalCenter
                                    // Broken/missing icon: initial
                                    // plate, never an empty slot
                                    // (Launcher/Dock parity).
                                    Rectangle { anchors.fill: parent
                                        radius: Theme.radiusMedia
                                        color: Theme.off
                                        visible: stageIcon.status
                                                 !== Image.Ready
                                        Text { anchors.centerIn: parent
                                            text: stageApp.modelData.name
                                                  .charAt(0).toUpperCase()
                                            color: Theme.text
                                            font.family: Theme.font
                                            font.pixelSize: Theme.title3
                                            font.bold: true } }
                                    Image { id: stageIcon
                                        anchors.fill: parent
                                        source: stageApp.modelData.icon
                                            ? "file://"
                                              + stageApp.modelData.icon : ""
                                        sourceSize.width: 80
                                        sourceSize.height: 80
                                        asynchronous: true
                                        visible: status === Image.Ready } }
                                Text { width: parent.width
                                       Accessible.ignored: true
                                       text: stageApp.modelData.name
                                       elide: Text.ElideRight
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.caption
                                       horizontalAlignment:
                                           Text.AlignHCenter } }
                            Rectangle { anchors.fill: parent; radius: Theme.radiusMedia
                                color: Theme.cardHover
                                opacity: stageAppArea.containsMouse
                                         && !ShellState.locked ? 1 : 0
                                Behavior on opacity { NumberAnimation {
                                    duration: Theme.reduceMotion
                                              ? 0 : Theme.fadeMs } } }
                            DwellArea { id: stageAppArea
                                anchors.fill: parent
                                dwellArmed: win.stageOn
                                onClicked: if (!ShellState.locked)
                                    Apps.launchExec(
                                        stageApp.modelData.exec)
                                onDwellActivated: Apps.launchExec(
                                    stageApp.modelData.exec) }
                            Accessible.role: Accessible.Button
                            Accessible.name: stageApp.modelData.name
                            Accessible.description: qsTr("Recent app")
                            Accessible.onPressAction:
                                if (!ShellState.locked)
                                    Apps.launchExec(
                                        stageApp.modelData.exec) } } }
                Column { width: parent.width; spacing: 8
                    visible: win.stageItems
                    Repeater { model: ["Downloads", "Trash"]
                        delegate: Item { id: stageItem
                            required property string modelData
                            width: stageCol.width
                            height: stageItemCol.implicitHeight
                            Column { id: stageItemCol
                                anchors.fill: parent; spacing: 2
                                GlassUI.GlassIcon {
                                    anchors.horizontalCenter:
                                        parent.horizontalCenter
                                    name: stageItem.modelData === "Trash"
                                          ? "trash" : "download"
                                    width: 28; height: 28
                                    color: Theme.text }
                                Text { width: parent.width
                                       Accessible.ignored: true
                                       text: stageItem.modelData
                                             === "Trash"
                                             && !Apps.trashEmpty
                                           ? qsTr("Trash (%1)").arg(
                                                 Apps.trashCount)
                                           : stageItem.modelData
                                       elide: Text.ElideRight
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.caption
                                       horizontalAlignment:
                                           Text.AlignHCenter } }
                            Rectangle { anchors.fill: parent; radius: Theme.radiusMedia
                                color: Theme.cardHover
                                opacity: stageItemArea.containsMouse
                                         && !ShellState.locked ? 1 : 0
                                Behavior on opacity { NumberAnimation {
                                    duration: Theme.reduceMotion
                                              ? 0 : Theme.fadeMs } } }
                            DwellArea { id: stageItemArea
                                anchors.fill: parent
                                dwellArmed: win.stageOn
                                onClicked: if (!ShellState.locked)
                                    stageItem.activate()
                                onDwellActivated: stageItem.activate() }
                            function activate() {
                                if (stageItem.modelData === "Trash")
                                    Apps.openTrash()
                                else Apps.openDownloads()
                            }
                            Accessible.role: Accessible.Button
                            Accessible.name: stageItem.modelData === "Trash"
                                && !Apps.trashEmpty
                                ? qsTr("Trash, %1 items").arg(Apps.trashCount)
                                : stageItem.modelData
                            Accessible.onPressAction:
                                if (!ShellState.locked) stageItem.activate()
                            } } }
                Item { id: stageWidget
                    width: parent.width
                    height: stageWidgetCol.implicitHeight
                    visible: win.stageWidgets
                    Column { id: stageWidgetCol
                        anchors.fill: parent; spacing: 2
                        Text { width: parent.width
                               Accessible.ignored: true
                               text: win.stageClock
                               color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.title3
                               font.bold: true
                               horizontalAlignment: Text.AlignHCenter }
                        Text { width: parent.width
                               Accessible.ignored: true
                               text: System.battery >= 0
                                   ? qsTr("Battery %1%").arg(
                                         System.battery)
                                   : qsTr("Mains power")
                               color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.caption
                               horizontalAlignment: Text.AlignHCenter } }
                    Rectangle { anchors.fill: parent; radius: Theme.radiusMedia
                        color: Theme.cardHover
                        opacity: stageWidgetArea.containsMouse
                                 && !ShellState.locked ? 1 : 0
                        Behavior on opacity { NumberAnimation {
                            duration: Theme.reduceMotion
                                      ? 0 : Theme.fadeMs } } }
                    DwellArea { id: stageWidgetArea
                        anchors.fill: parent
                        dwellArmed: win.stageOn && win.stageWidgets
                        onClicked: if (!ShellState.locked)
                            ShellState.toggleWidgets()
                        onDwellActivated: ShellState.toggleWidgets() }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Widgets")
                    Accessible.description: (win.stageClock !== ""
                        ? win.stageClock + ", " : "")
                        + (System.battery >= 0
                           ? qsTr("Battery %1%").arg(System.battery)
                           : qsTr("Mains power"))
                    Accessible.onPressAction:
                        if (!ShellState.locked)
                            ShellState.toggleWidgets() }
            }
            }
            GlassScrollBar { target: stageFlick
                anchors.right: parent.right; anchors.rightMargin: 2
                anchors.top: parent.top; anchors.topMargin: 12
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 12 }
        }

    }
    // Shared personalisation (Settings writes ~/.config/GlassOS/
    // glass-ui.conf; ShellPrefs watches it): appearance, accent, glass
    // strength and a11y comfort apply to the shell live, no restart.
    // Option whitelists as constants: applyShared rebuilt four
    // array literals on every shared-store change.
    readonly property var _iconStyles: ["Dark", "Clear", "Tinted"]
    readonly property var _filterTypes:
        ["Red/Green", "Green/Red", "Blue/Yellow"]
    readonly property var _pointerColours: ["White", "Black"]
    readonly property var _captionStyles:
        ["Large text", "Classic", "Transparent background"]
    function asBool(v, fallback) {
        if (v === undefined || v === null || v === "") return fallback
        return v === true || v === "true" || v === 1 || v === "1"
    }
    function applyShared() {
        Theme.light = ShellPrefs.appearanceLight()
        var accent = String(ShellPrefs.sharedGet("appearance/accent", ""))
        // A corrupt/hand-edited accent assigned straight to the
        // color property becomes black shell-wide; only accept
        // a hex colour (what Settings writes).
        if (/^#[0-9a-fA-F]{3,8}$/.test(accent))
            Theme.accentBase = accent
        var alpha = Number(ShellPrefs.sharedGet("appearance/glassAlpha", 0.2))
        // NaN alpha: alpha > 0 is false, so the old value stuck
        // forever; fall back to the Clear preset instead.
        Theme.glassAlpha = isFinite(alpha) && alpha > 0
            ? Math.min(0.95, Math.max(0.1, alpha)) : 0.2
        Theme.reduceMotion = asBool(
            ShellPrefs.sharedGet("a11y/reduceMotion", ""),
            ShellPrefs.getString("a11y/reduce-motion", "0") === "1")
        Theme.reduceTransparency = asBool(
            ShellPrefs.sharedGet("a11y/reduceTransparency", ""),
            ShellPrefs.getString("a11y/reduce-transparency", "0") === "1")
        // Settings > Accessibility > Display (a11y/*) and
        // Appearance (customize/appearance-*): shell-wide, live.
        Theme.increaseContrast = asBool(ShellPrefs.sharedGet(
            "a11y/a11y-display-increase-contrast", ""), false)
        Theme.differentiateWithoutColour = asBool(
            ShellPrefs.sharedGet(
                "a11y/a11y-display-differentiate-without-colour", ""),
            false)
        Theme.reduceFlashing = asBool(ShellPrefs.sharedGet(
            "a11y/a11y-display-reduce-flashing-lights", ""), false)
        var style = String(ShellPrefs.sharedGet(
            "customize/appearance-icon-widget-style", "Default"))
        Theme.iconWidgetStyle = root._iconStyles.indexOf(style) >= 0
            ? style : "Default"
        Theme.tintWithWallpaper = asBool(ShellPrefs.sharedGet(
            "customize/appearance-tint-windows-with-wallpaper-colour",
            ""), true)
        var sidebar = String(ShellPrefs.sharedGet(
            "customize/appearance-sidebar-icon-size", "Medium"))
        Theme.sidebarIconSize = sidebar === "Small" ? 14
            : sidebar === "Large" ? 18 : 16
        Theme.scrollBars = String(ShellPrefs.sharedGet(
            "customize/appearance-show-scroll-bars", "Automatic"))
        Theme.scrollBarClick = String(ShellPrefs.sharedGet(
            "customize/appearance-click-in-the-scroll-bar-to",
            "Jump to the next page"))
        // Full Keyboard Access (Accessibility > Keyboard) and
        // Keyboard navigation (Keyboard pane) both turn on Tab
        // access to shell panels/controls + the strong focus ring.
        Theme.keyboardNavigation = asBool(ShellPrefs.sharedGet(
            "customize/keyboard-keyboard-navigation", ""), false)
            || asBool(ShellPrefs.sharedGet(
                "a11y/a11y-keyboard-full-keyboard-access", ""), false)
        Theme.dwellControl = asBool(ShellPrefs.sharedGet(
            "a11y/a11y-pointer-dwell-control", ""), false)
        Theme.autoPlayAnimated = asBool(ShellPrefs.sharedGet(
            "a11y/a11y-display-auto-play-animated-images", ""), true)
        // Filter type/intensity (Accessibility > Display): the
        // shell accent/alert colours follow them, but only while
        // KWin Colour filters is actually on (kwinrc, read via
        // System) -- picking a type alone never recolours the
        // shell behind the feature toggle's back.
        var filterType = String(ShellPrefs.sharedGet(
            "a11y/a11y-display-filter-type", "Greyscale"))
        Theme.colourFilterType =
            root._filterTypes.indexOf(filterType) >= 0
            ? filterType : "Greyscale"
        colourFiltersOn = System.colourFiltersEnabled()
        var intensity = Number(ShellPrefs.sharedGet(
            "a11y/a11y-display-filter-intensity", 0.5))
        Theme.colourFilterIntensity = colourFiltersOn
            ? Math.min(1, Math.max(0,
                isNaN(intensity) ? 0.5 : intensity)) : 0
        // Pointer colour (Accessibility > Display): shell focus
        // ring + dwell bar. Absent = Accent, the pre-row look.
        var pointer = String(ShellPrefs.sharedGet(
            "a11y/a11y-display-pointer-colour", "Accent"))
        Theme.pointerColour =
            root._pointerColours.indexOf(pointer) >= 0
            ? pointer : "Accent"
        // Caption style (Accessibility > Captions): restyles the
        // banners that caption spoken announcements.
        var caption = String(ShellPrefs.sharedGet(
            "a11y/a11y-captions-caption-style", "Default"))
        Theme.captionStyle =
            root._captionStyles.indexOf(caption) >= 0
            ? caption : "Default"
        // Swipe between pages (Mouse + Trackpad): horizontal
        // scrolling in an open shell panel switches panels
        // (ShellState). Wheel events do not say which device
        // sent them, so the rows share one switch: turning
        // either row Off disables it; both rows say so.
        Theme.mouseSwipePages = String(ShellPrefs.sharedGet(
            "customize/mouse-swipe-between-pages",
            "Scroll left or right with one finger")) !== "Off"
            && String(ShellPrefs.sharedGet(
                "customize/trackpad-swipe-between-pages",
                "Scroll left or right with two fingers")) !== "Off"
        ShellPrefs.syncGlassEffect(Theme.glassAlpha,
            Theme.reduceTransparency, Theme.increaseContrast,
            !Theme.light)
        Theme.tintColour = Theme.tintWithWallpaper
            ? Theme.filtered(
                  ShellPrefs.wallpaperAverageColour(Theme.light))
            : "transparent"
    }
    // Colour filters lives in kwinrc, not the shared store:
    // System watches that file and emits only on a real flip,
    // so there is no 4 s poll re-reading kwinrc forever.
    property bool colourFiltersOn: false
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() { applyShared() } }
    // fn key (Settings > Keyboard > Press fn key to, and
    // Accessibility > Press fn for accessibility controls):
    // System watches the key and emits; the panels are QML's.
    // Emoji opens Search on its emoji results (copy on pick).
    Connections { target: ShellState
                  function onLockedChanged() {
                      System.setLockedHint(ShellState.locked) } }
    Connections { target: System
        // logind / voice lock requests raise the lock surface;
        // ShellState flips mirror back into logind LockedHint.
        function onLockRequested() { ShellState.requestLock() }
        function onColourFiltersChanged(on) {
            if (on !== root.colourFiltersOn) root.applyShared() }
        function onAccessibilityRequested() {
            if (!ShellState.locked)
                ShellState.toggleAccessibility() }
        function onEmojiRequested() {
            if (ShellState.locked) return
            ShellState.pendingSearchText = "emoji"
            if (!ShellState.searchOpen) ShellState.toggleSearch() } }
    // Screenshot QA only: ShellPrefs qa/surface (+ qa/light, qa/menu,
    // qa/dock-pointer) opens one surface at startup so the GLASS_SCREENSHOT
    // hook can capture it enlarged. Unset in normal sessions; opening a
    // panel is all it can do.
    Component.onCompleted: {
        applyShared()
        System.playEarcon("startup")
        if (ShellPrefs.getString("qa/light", "") === "1") Theme.light = true
        var surface = ShellPrefs.getString("qa/surface", "")
        if (surface === "search") ShellState.searchOpen = true
        else if (surface === "launcher") ShellState.launcherOpen = true
        else if (surface === "controlcentre") ShellState.controlCentreOpen = true
        else if (surface === "notifications") ShellState.notificationsOpen = true
        else if (surface === "widgets") ShellState.widgetsOpen = true
        else if (surface === "lock") ShellState.locked = true
        var menu = ShellPrefs.getString("qa/menu", "")
        if (menu !== "") { menuBar.openMenu = menu; menuBar.menuX = 74; menuBar.y = 40 }
        var submenu = ShellPrefs.getString("qa/menu-submenu", "")
        if (submenu !== "") menuBar.openSubmenuFor(submenu)
        if (surface !== "" || menu !== "") {
            // Plain-window fallback has no anchors to size these surfaces.
            menuBar.width = 1600
            wallpaper.width = 1600; wallpaper.height = 1000
            lockScreen.width = 1600; lockScreen.height = 1000
        }
        var pointer = ShellPrefs.getString("qa/dock-pointer", "")
        if (pointer !== "") dock.pointerX = parseFloat(pointer)
    }
}
