// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap, glass-ui bdc695f): on Qt 6.4 a Loader cannot instantiate
// ANY bound sourceComponent -- "Cannot instantiate bound
// component outside its creation context", item stays null.
// Under Bound the analogue-clock Canvas and every menu/
// submenu row glyph, check and chevron icon silently
// never existed. Unbound, Loader captures of id.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint
// calls unqualified without Bound, so silence only that check.
// qmllint disable unqualified
import QtQuick
import QtQml // Timer/Connections/Shortcut live in QtQml
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Menu bar compatibility layer (Pratik Dec 18): titles follow the
// FOCUSED app like macOS -- Vision system menu (Vision only;
// full name lives only in About), then the app name
// (About/Settings/Quit for THAT app), then its File/Edit/View/Window/
// Help menus from FocusedApp (Glass publish / dbusmenu / first-run
// profile), plus an injected back custom control. Tracking menus
// (mac grammar): click a title to open,
// hover across titles to track, click again / click away / Escape to close,
// arrow keys + Return while open (main.cpp grants the surface keyboard
// focus only while a menu is open; idle, keys stay with the app).
// Every item runs
// a real shell action or is honestly disabled with the reason on its right
// (the shell cannot inject Edit/Window commands into foreign apps).
// The surface grows downward while a menu is open; exclusive zone stays
// 28px (main.cpp), so the dropdown floats over app content like macOS.
Window {
    id: win
    objectName: "menubar"; visible: false
    opacity: ShellState.locked ? 0 : 1
    // Stay expanded while the exit fade runs (opacity > 0.01): binding
    // height to openMenu alone collapsed to 28px instantly and the
    // fade happened off-window.
    // +18, not +10 (batch95): GlassPanel's shadow reaches
    // 14px below the panel, but the old slack was 6px under
    // the menu (y 32 vs 28+height+10) and 10px under a
    // submenu, so the falloff was cut hard at the surface
    // edge. 28+height+18 leaves exactly 14 under the menu
    // and 18 under a submenu; panel position/size unchanged.
    // Tray help tag (batch1082): the tooltip pill is a window
    // overlay below the bar, so the surface grows to hold it
    // (28 bar + 10 gap + up to 3-line tag + margin) like menus.
    property bool trayTipShown: false
    height: win.openMenu !== "" || menuPanel.opacity > 0.01
            ? Math.max(28 + menuPanel.height,
                       submenuPanel.opacity > 0.01
                       ? submenuPanel.y + submenuPanel.height : 0) + 18
            : win.trayTipShown ? 28 + 10 + 64 + 6 : 28
    color: "transparent"
    flags: Qt.FramelessWindowHint
    property string openMenu: ""
    // batch882 (Testing batch879 F1-F10): press-drag-release
    // tracking, scroll-into-view, capped submenu, narrow/RTL/
    // locked/AT/keyboard grammar. Markup/AutoText excluded:
    // Security batch866 READY covers it, not duplicated.
    readonly property bool rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    readonly property int maxTrayItems: Math.max(0, Math.min(12,
        Math.floor((win.width - 560) / 32)))
    // Retained for the exit fade: itemsFor("") is empty, so rendering
    // from openMenu blanked + shrank the panel as it faded.
    property string lastMenu: ""
    readonly property string shownMenu: win.openMenu !== ""
                                        ? win.openMenu : win.lastMenu
    // itemsFor() builds a fresh array+objects per call; the pill
    // bindings + Repeater model each called it, so one highlight
    // move allocated the menu ~5x and any dependency flip inside
    // itemsFor (Theme.light, ShellState panels)
    // handed the Repeater a new model identity, recreating every
    // row delegate. Snapshot, rebuilt imperatively ONLY on
    // deliberate in-menu changes (open/switch, confirm arm,
    // appearance flip, display-mode refill) -- never by binding.
    // A binding also re-ran on FocusedApp.changed, so a desktop
    // click flipping focus to the Files fallback destroyed every
    // row delegate while hover handlers were still on the stack
    // (Dec 23 crash family; same "object destroyed while one of
    // its QML signal handlers is in progress" as the Settings
    // SIGABRT). While a menu is open its rows are frozen, like
    // macOS; the next open rebuilds from live state.
    property var shownItems: []
    function rebuildShownItems() {
        var items = win.itemsFor(win.shownMenu)
        // Type-ahead lowercased every label per keystroke;
        // cache it on the row once per rebuild (Dock's
        // labelLower pattern).
        for (var i = 0; i < items.length; ++i)
            if (items[i].label && items[i].labelLower === undefined)
                items[i].labelLower = items[i].label.toLowerCase()
        win.shownItems = items
    }
    Connections { target: Theme
                  function onLightChanged() {
                      if (win.openMenu !== "")
                          win.rebuildShownItems() } }
    property var lastSubmenu: []
    readonly property var shownSubmenu: win.submenu.length > 0
                                        ? win.submenu : win.lastSubmenu
    property real menuX: 14
    property real titlePillX: 12
    property real titlePillW: 0
    property bool titlePillShown: false
    property int highlight: -1
    property int highlightRow: 0
    onHighlightChanged: { if (win.highlight >= 0)
                            win.highlightRow = win.highlight
                          win.ensureHighlightVisible() }
    // Signature-cached: a fresh array per focus change (every
    // alt-tab / dbusmenu update) recreated every title
    // delegate even when the strings were identical.
    // Titles carry a stable id beside the label: openMenu holds
    // the ID, never the label. Keying by label shadowed any app
    // menu titled exactly like the app (itemsFor matched the app
    // menu first) and forced the Files/File stem-dedupe that
    // dropped Finder's File menu from the bar. Ids: "Vision",
    // "__app__" (bold app name), "menu:<title>" (app-published).
    property var titles: [{ id: "Vision", label: "Vision" }]
    property string _titlesSig: "\u0000"
    // Refresh imperatively on FocusedApp.changed: writing the
    // cache inside the titles binding was a binding loop
    // (render log Dec 19) -- a binding must never write a
    // property it reads.
    // App-name/menu-title adjacency is mac grammar, not a
    // duplicate: Finder shows "Finder File Edit View Go Window
    // Help", so Files shows exactly "Vision Files File Edit
    // View Go Window Help" (Pratik, Dec 20) -- the bold app
    // name is the app menu, File is a different menu with
    // different items. (The Dec 19 stem-dedupe dropped
    // File/Edit/Help here; that broke the grammar.) What IS
    // deduped is a literal collision with a title already in
    // the bar -- Vision, the bold app name, or an earlier
    // published menu -- compared trimmed, mnemonic-stripped
    // ("&File"/"_File" from Qt/GTK dbusmenu) and case-folded,
    // first one wins. The old loop started past Vision/app, so
    // an app exporting a menu titled like itself (Unity-style
    // app menus, some dbusmenu apps) showed the name twice:
    // "Vision Files Files File ...". A colliding menu's items
    // are not lost: itemsFor("__app__") merges them into the
    // app menu. Files/File never collide (different keys), so
    // the Finder grammar above is untouched. Audited Dec 20:
    // none of the 20 shipped apps publishes a menu titled like
    // itself (Files File/Edit/View/Go/Window/Help, Terminal
    // Shell/..., the rest File/Edit/Window/Help or their own
    // real set); foreign apps show only exported dbusmenu
    // titles plus the real Window menu (focusedapp.cpp).
    function _titleLabel(s) {
        return String(s || "").trim()
            .replace(/^&(?=[^&])|^_(?=[^_])/, "").trim()
    }
    function _titleKey(s) { return win._titleLabel(s).toLowerCase() }
    // Focus churn while a menu is open (desktop click flipping
    // to the Files fallback, dbusmenu republish) must not swap
    // the titles model under live hover handlers -- delegate
    // destruction mid-handler is the Dec 23 crash family.
    // Queue the refresh; onOpenMenuChanged applies it on close.
    property bool _titlesRefreshPending: false
    function refreshTitles() {
        if (win.openMenu !== "") {
            win._titlesRefreshPending = true; return }
        var appLabel = win._titleLabel(FocusedApp.appName)
        var t = [{ id: "Vision", label: "Vision" }]
        if (appLabel !== "")
            t.push({ id: "__app__", label: appLabel })
        var seen = { "vision": true }
        seen[appLabel.toLowerCase()] = true
        var menus = FocusedApp.menus
        for (var i = 0; i < menus.length; ++i) {
            var title = menus[i].title
            var label = win._titleLabel(title)
            if (!label || seen[label.toLowerCase()]) continue
            seen[label.toLowerCase()] = true
            // Id keeps the raw published title: itemsFor looks
            // the menu up by exact title in FocusedApp.menus.
            t.push({ id: "menu:" + title, label: label })
        }
        var sig = t.map(function(x) { return x.id }).join("\u0001")
            + "\u0002" + FocusedApp.appName
        if (sig === win._titlesSig) return
        win._titlesSig = sig
        win.titles = t
        // Stale-openMenu validation: an app menu whose title
        // vanished (app quit / republished without it) must not
        // stay "open" over rows that no longer exist. Deferred:
        // refresh can run inside a FocusedApp signal handler.
        if (win.openMenu.indexOf("menu:") === 0) {
            var alive = false
            for (var j = 0; j < t.length; ++j)
                if (t[j].id === win.openMenu) alive = true
            if (!alive) Qt.callLater(function() {
                if (win.openMenu.indexOf("menu:") === 0)
                    win.closeAll() })
        }
    }
    // Activation-storm coalescing (window-move crash audit
    // Dec 23): dragging window after window fires
    // FocusedApp.changed per drag start; rebuilding the titles
    // model on every emit destroyed/recreated title delegates
    // at frame rate, inside whatever handler was on the stack.
    // Leading edge stays instant (single alt-tab), a burst
    // inside 300ms collapses to one trailing refresh.
    property double _lastTitlesRefreshMs: 0
    Timer { id: titlesChurnTimer; interval: 150
            onTriggered: { win._lastTitlesRefreshMs = Date.now()
                           win.refreshTitles() } }
    function noteFocusChurn() {
        var now = Date.now()
        if (now - win._lastTitlesRefreshMs >= 300) {
            win._lastTitlesRefreshMs = now
            win.refreshTitles()
        } else titlesChurnTimer.restart()
    }
    Connections { target: FocusedApp
                  function onChanged() { win.noteFocusChurn() } }
    // Dropdown refraction rects (glass-rects-menubar.json). The
    // 28px strip publishes nothing and the effect renders no glass
    // for it: fully transparent bar, text on wallpaper.
    property string _lastRectKey: ""
    // True only on actual geometry change (0.5px quantised):
    // rect timer stops once settled instead of spinning
    // 16x33ms identical publishes; publish->resize loop
    // cannot sustain itself. Closed-menu exit still ticks
    // to the final empty publish below.
    function publishRects() {
        var out = []
        // Exit fade counts: closing used to publish empty at
        // once, dropping the backdrop under a still-visible
        // dropdown; menu-switch x/height springs glide too.
        if (win.openMenu !== "" || menuPanel.opacity > 0.01) {
            var mp = menuPanel.mapToItem(null, 0, 0)
            var mq = menuPanel.mapToItem(null, menuPanel.width,
                                         menuPanel.height)
            out.push([mp.x, mp.y, mq.x - mp.x, mq.y - mp.y,
                      menuPanel.radius * (mq.x - mp.x)
                      / menuPanel.width])
            if (win.submenu.length > 0
                    || submenuPanel.opacity > 0.01) {
                var sp = submenuPanel.mapToItem(null, 0, 0)
                var sq = submenuPanel.mapToItem(
                    null, submenuPanel.width, submenuPanel.height)
                out.push([sp.x, sp.y, sq.x - sp.x, sq.y - sp.y,
                          submenuPanel.radius * (sq.x - sp.x)
                          / submenuPanel.width])
            }
        }
        var key = JSON.stringify(out.map(function(r) {
            return r.map(function(v) {
                return Math.round(v * 2) / 2 }) }))
        if (key === win._lastRectKey) return false
        win._lastRectKey = key
        ShellPrefs.publishGlassRects("menubar", out)
        return true
    }
    property int rectTrackTicks: 0
    property int _rectUnchanged: 0
    function trackRects() { win.rectTrackTicks = Theme.rectTrackTicks
                            win._rectUnchanged = 0
                            // Publish NOW: waiting for the first
                            // 33ms tick left the KWin glass rect
                            // (dark blur) trailing behind a snapped
                            // menu -- Pratik Dec 20 black trail.
                            win.publishRects()
                            rectTimer.restart() }
    Timer { id: rectTimer; interval: Theme.rectTrackMs; repeat: true
            onTriggered: {
                if (win.publishRects()) win._rectUnchanged = 0
                else if (++win._rectUnchanged >= 2
                         && win.openMenu !== "") { stop(); return }
                if (--win.rectTrackTicks <= 0) { stop()
                    if (win.openMenu === "") {
                        win._lastRectKey = "[]"
                        ShellPrefs.publishGlassRects(
                            "menubar", []) } } } }
    onHeightChanged: win.trackRects()
    // Lock-first power actions (security batch25 P1-A): logout,
    // restart, shutdown and sleep raise the lock surface
    // BEFORE the session ends / the machine suspends, so a failed terminate or a wake
    // never lands on an unlocked desktop the user believes is
    // gone. Deferred one beat so the lock actually paints --
    // logoutSession() blocks on logind D-Bus, and calling it in
    // the same frame as requestLock() would freeze the GUI
    // before the lock surface maps. If PAM is unavailable
    // requestLock() refuses and the action still proceeds (the
    // greeter is the lock for logout; no fake lock is claimed).
    property string pendingPowerAction: ""
    Timer { id: powerTimer; interval: 400
            onTriggered: {
                var a = win.pendingPowerAction
                win.pendingPowerAction = ""
                if (a !== "") System.sessionAction(a) } }
    function lockThen(action) {
        ShellState.requestLock()
        win.pendingPowerAction = action
        powerTimer.restart() }
    // Top-bar ink (video 00:05-31:05): ALWAYS white on the
    // transparent bar, light or dark appearance, with a dark
    // halo for legibility over pale wallpaper. Only the solid
    // Reduce Transparency / Increase Contrast bar takes Theme
    // ink (white on its near-white light fill would vanish).
    // F10: RT/IC alone solidify (was showBackground-gated, so
    // RT/IC left white ink on transparent over pale wallpaper).
    // Clear (RT/IC off) stays truly clear.
    readonly property bool solidBar: Theme.reduceTransparency
        || Theme.increaseContrast
    readonly property color barInk: win.solidBar ? Theme.text
                                                 : "white"
    readonly property color barInkDim: win.solidBar ? Theme.muted
        : Qt.rgba(1, 1, 1, 0.78)
    // Light appearance over pale wallpaper (batch10 P1: white
    // clock/icons washed out on the pale right): text takes a
    // full outline (below), icons get a dark underlay copy --
    // ink stays white (video), bar stays fully transparent,
    // no strip/scrim. Halo alpha 0.6 (batch11 P2: at 0.8 the
    // clock read bold-shadowed vs the video's softer halo;
    // outline kept, only the shadow weight drops).
    readonly property color barHalo: win.solidBar
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, Theme.light ? 0.6 : 0.45)
    readonly property int barTextStyle: win.solidBar || !Theme.light
        ? Text.Raised : Text.Outline
    // Batch48: dropdown + submenu panels are a single weak
    // Theme.glass veil (dark 0.30 Clear, same as Launcher
    // batch45 -- menuGlass token is glassStrong but these
    // panels never adopted it) and their muted lines --
    // shortcut/detail, disabled rows, chevrons -- sat at
    // white 0.72 with no halo, washed over the pink/mustard
    // bands in Dark (Vision power/user menu included; same
    // class NC41 Widgets42 CC43 Accessibility44 Launcher45
    // desktop46 Lock47, same study wallpaper proof; Search
    // double-glass + Dock-context/Stage glassStrong legible,
    // not duplicated). CC recipe: Dark muted ink white 0.88
    // (Increase Contrast / Light keep Theme.muted) +
    // Text.Outline black 0.65 halo on menu ink/muted lines
    // + DemiBold muted lines in Dark only. Light keeps dark
    // ink + Raised white halo + regular. Highlight rows keep
    // white-on-accent with no halo. No scrim/slab, Clear/
    // Tinted and the veil untouched.
    readonly property color menuMuted: Theme.increaseContrast
        || Theme.light ? Theme.muted : Qt.rgba(1, 1, 1, 0.88)
    readonly property int menuTextStyle: Theme.light
        ? Text.Raised : Text.Outline
    readonly property color menuHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.65)
    readonly property int menuMutedWeight: Theme.light
        ? Font.Normal : Font.DemiBold
    readonly property color barHover: win.solidBar ? Theme.off
        : Qt.rgba(0, 0, 0, 0.16)
    // Settings ▸ Menu Bar (shared customize/*, live via watcher).
    property bool showBackground: false
    property bool clockSeconds: false
    property string clockSig: ""
    property bool clockDate: true
    property bool clockDay: true
    property bool showWifi: true
    // Settings > VPN > Show VPN status in menu bar (default off,
    // macOS grammar): pill appears only while a VPN is active.
    property bool showVpn: false
    property bool showBluetooth: false
    property bool showSound: false
    property bool showBattery: false
    property bool showBatteryPct: false
    // Settings > Devices > Notify if a device has issues
    // charging (shared customize/*, live): a low-battery
    // warning capsule in the bar at 20% or below, click to
    // dismiss until the charge recovers past 25%. The shell
    // has no per-device charging state, so low charge is the
    // honest trigger and the Settings row says so.
    property bool chargingNotify: true
    property bool batteryWarnDismissed: false
    Connections { target: System
        function onChanged() {
            if (System.battery > 25)
                win.batteryWarnDismissed = false } }
    property bool showSearch: true
    property bool showWidgets: false
    // Controls row (Settings > Menu Bar): Focus name, Display,
    // Now Playing and Accessibility shortcuts icons; the input
    // menu (Settings > Keyboard) and fast-user menu (Settings >
    // Menu Bar / Lock Screen / Users, one shared key family).
    property bool showFocus: true
    property bool showDisplay: false
    // Settings > Displays > Allow resolution changes from the
    // menu bar: on = the Display icon lists resolutions
    // (System.displayModes, gated there too); off = the icon
    // opens Control Centre as before.
    property bool allowResolution: false
    property var displayModeItems: []
    property string displayModeError: ""
    property bool showNowPlaying: true
    property bool showA11y: false
    // Opt-in icons (Settings > Menu Bar checks, default off):
    // click opens the matching Settings pane.
    property bool showNearby: false
    property bool showStage: false
    property bool showMirror: false
    property bool showBackup: false
    property bool showInputMenu: false
    // Keyboard > Dictation mic: shown only while the row is on.
    property bool showDictation: false
    property string inputLayoutCode: ""
    property string fastUserStyle: "Off"
    property string fastUserWhen: "When Active"
    property bool fastUserEnabled: true
    readonly property bool fastUserShown:
        win.fastUserEnabled && win.fastUserStyle !== "Off"
        && win.fastUserWhen !== "Never"
        && (win.fastUserWhen !== "When Active"
            || ShellPrefs.sessionCount() > 1)
    // Settings > Menu Bar / Date & Time (shared customize/*):
    // clock style, flashing separators, 24-hour, date format.
    property string clockStyle: "Glass"
    property bool clockFlash: false
    property bool clock24h: false
    property string clockDateFormat: "d MMM"
    property bool colonOn: true
    // Clock menu-bar presence (reader side of glass-clock's
    // clock/menuBar* publish, apps/glass-clock/src/menubarstate.h):
    // a running/paused/finished timer or a stopwatch with time on
    // it shows beside the clock, ticking locally from the anchor
    // (timer end / stopwatch start) instead of the app rewriting
    // the shared store every second. The store watcher re-reads
    // on publish; the 1 s tick below only recomputes the text.
    property bool clockItemVisible: false
    property string clockItemKind: ""
    property string clockItemText: ""
    property string clockItemLabel: ""
    property string clockItemAccessible: ""
    property bool clockItemRunning: false
    property bool clockItemFinished: false
    property real clockItemAnchorMs: 0
    property real clockItemBaseMs: 0
    property real clockItemUpdatedMs: 0
    // Stopwatch laps (clock/menuBarLapCount / LastLapMs /
    // LapsTotalMs): count + last lap are published state, the
    // current lap ticks locally (elapsed - lapsTotal, the
    // MenuBarState::currentLapMsAt contract) on the same 1 s
    // tick as the elapsed text — no per-second store writes.
    // Zeroed for a timer / hidden item whatever stale keys a
    // previous stopwatch left behind, and junk values (last
    // lap past the laps total, total past elapsed) hide the
    // lap text rather than rendering nonsense.
    property int clockItemLapCount: 0
    property real clockItemLastLapMs: 0
    property real clockItemLapsTotalMs: 0
    property string clockItemLapText: ""
    readonly property bool clockItemLapsShown:
        win.clockItemVisible && win.clockItemKind === "stopwatch"
        && win.clockItemLapCount > 0
        && win.clockItemLapText !== ""
    function clockNum(key) {
        var v = Number(ShellPrefs.sharedGet("clock/" + key, 0))
        return isFinite(v) ? v : 0
    }
    function formatClockDuration(ms, ceilSecond) {
        if (ms < 0) ms = 0
        var secs = ceilSecond ? Math.ceil(ms / 1000)
                              : Math.floor(ms / 1000)
        var h = Math.floor(secs / 3600)
        var m = Math.floor(secs % 3600 / 60)
        var sec = secs % 60
        function pad(n) { return (n < 10 ? "0" : "") + n }
        return h > 0 ? h + ":" + pad(m) + ":" + pad(sec)
                     : m + ":" + pad(sec)
    }
    // Recompute the shown text from the anchor at now (the
    // textAt() contract): a running timer past its end reads
    // finished even if Clock and the daemon are both dead.
    function tickClockItem() {
        if (!win.clockItemVisible) return
        var now = Date.now()
        if (win.clockItemKind === "timer") {
            if (win.clockItemRunning
                    && win.clockItemAnchorMs > 0) {
                var left = win.clockItemAnchorMs - now
                if (left <= 0) {
                    win.clockItemFinished = true
                    win.clockItemRunning = false
                    win.clockItemText = "0:00"
                    return
                }
                win.clockItemText =
                    win.formatClockDuration(left, true)
            } else {
                win.clockItemText = win.formatClockDuration(
                    win.clockItemFinished ? 0
                                          : win.clockItemBaseMs,
                    true)
            }
        } else if (win.clockItemKind === "stopwatch") {
            var elapsed = win.clockItemBaseMs
            if (win.clockItemRunning
                    && win.clockItemAnchorMs > 0)
                elapsed = now - win.clockItemAnchorMs
            else if (win.clockItemRunning
                     && win.clockItemUpdatedMs > 0)
                // Anchorless running publish (older Clock):
                // base + time since publish, as textAt().
                elapsed = win.clockItemBaseMs
                    + Math.max(0, now - win.clockItemUpdatedMs)
            if (elapsed < 0) elapsed = 0
            win.clockItemText =
                win.formatClockDuration(elapsed, false)
            win.tickClockLaps(elapsed)
        }
    }
    // Lap text beside the elapsed time: "2 laps · last 0:35 ·
    // 0:12" (count, newest completed lap, current lap ticking
    // — frozen while paused, since elapsed is). Hidden for a
    // timer and for a stopwatch with no laps yet.
    function tickClockLaps(elapsed) {
        if (win.clockItemKind !== "stopwatch"
                || win.clockItemLapCount <= 0
                || win.clockItemLastLapMs <= 0
                || win.clockItemLapsTotalMs <= 0
                || win.clockItemLastLapMs
                   > win.clockItemLapsTotalMs
                || win.clockItemLapsTotalMs > elapsed) {
            win.clockItemLapText = ""
            return
        }
        var current = elapsed - win.clockItemLapsTotalMs
        win.clockItemLapText = qsTr("%1 %2 · last %3 · %4")
            .arg(win.clockItemLapCount)
            .arg(win.clockItemLapCount === 1 ? qsTr("lap")
                                             : qsTr("laps"))
            .arg(win.formatClockDuration(
                     win.clockItemLastLapMs, false))
            .arg(win.formatClockDuration(current, false))
    }
    // Accessible name: the published spoken form already
    // carries "2 laps, last lap …" and stays stable between
    // publishes (a name changing every second would chatter
    // through a screen reader); only an older publish with
    // no spoken form gets laps composed here, from the same
    // static count/last-lap state.
    function clockItemAccessibleName() {
        var base = win.clockItemAccessible !== ""
            ? win.clockItemAccessible : win.clockItemText
        if (win.clockItemAccessible === ""
                && win.clockItemLapsShown)
            base += qsTr(", %1 %2, last lap %3")
                .arg(win.clockItemLapCount)
                .arg(win.clockItemLapCount === 1
                     ? qsTr("lap") : qsTr("laps"))
                .arg(win.formatClockDuration(
                         win.clockItemLastLapMs, false))
        return base + qsTr(". Open Clock")
    }
    function refreshClockItem() {
        win.clockItemVisible = win.asBool(
            ShellPrefs.sharedGet("clock/menuBarVisible", ""),
            false)
        win.clockItemKind = String(ShellPrefs.sharedGet(
            "clock/menuBarKind", "") || "")
        if (win.clockItemKind !== "timer"
                && win.clockItemKind !== "stopwatch")
            win.clockItemVisible = false
        win.clockItemLabel = String(ShellPrefs.sharedGet(
            "clock/menuBarLabel", "") || "")
        win.clockItemAccessible = String(ShellPrefs.sharedGet(
            "clock/menuBarAccessibleText", "") || "")
        win.clockItemRunning = win.asBool(
            ShellPrefs.sharedGet("clock/menuBarRunning", ""),
            false)
        win.clockItemFinished = win.asBool(
            ShellPrefs.sharedGet("clock/menuBarFinished", ""),
            false)
        win.clockItemAnchorMs = win.clockNum("menuBarAnchorMs")
        win.clockItemBaseMs = win.clockNum("menuBarBaseMs")
        win.clockItemUpdatedMs = win.clockNum("menuBarUpdatedAtMs")
        // Laps are stopwatch-only: a timer (or hidden item)
        // zeroes them here even if stale keys linger, so a
        // kind switch never shows the old stopwatch's laps.
        var laps = win.clockItemKind === "stopwatch"
        win.clockItemLapCount = laps
            ? Math.max(0, Math.min(100000,
                  Math.floor(win.clockNum("menuBarLapCount"))))
            : 0
        win.clockItemLastLapMs = laps
            ? Math.max(0, win.clockNum("menuBarLastLapMs")) : 0
        win.clockItemLapsTotalMs = laps
            ? Math.max(0, win.clockNum("menuBarLapsTotalMs")) : 0
        if (!laps) win.clockItemLapText = ""
        win.tickClockItem()
    }
    function prefStr(key, fallback) {
        var v = ShellPrefs.sharedGet("customize/" + key, "")
        return v === undefined || v === null || v === "" ? fallback
                                                         : String(v)
    }
    function asBool(v, fallback) {
        if (v === undefined || v === null || v === "") return fallback
        return v === true || v === "true" || v === 1 || v === "1"
    }
    function pref(key, fallback) {
        return win.asBool(ShellPrefs.sharedGet("customize/" + key, ""),
                          fallback)
    }
    function refreshPrefs() {
        win.showBackground = win.pref(
            "menu-bar-show-menu-bar-background", false)
        win.clockSeconds = win.pref("menu-bar-show-seconds", false)
        win.clockDate = win.pref("menu-bar-show-date", true)
        win.clockDay = win.pref("menu-bar-show-day-of-the-week", true)
        win.showWifi = win.pref("menu-bar-wi-fi", true)
        win.showVpn = win.pref("vpn-show-vpn-status-in-menu-bar",
                               false)
        win.showBluetooth = win.pref("menu-bar-bluetooth", false)
        win.showSound = win.pref("menu-bar-sound", false)
        win.showBattery = win.pref("menu-bar-battery", false)
        win.showBatteryPct = win.pref("menu-bar-show-battery-percentage",
                                      false)
        win.chargingNotify = win.pref(
            "devices-notify-if-a-device-has-issues-charging", true)
        win.showSearch = win.pref("menu-bar-search", true)
        win.showWidgets = win.pref("menu-bar-widgets", false)
        win.showFocus = win.pref("menu-bar-focus", true)
        win.showDisplay = win.pref("menu-bar-display", false)
        win.allowResolution = win.pref(
            "displays-allow-resolution-changes-from-the-menu-bar",
            false)
        if (!win.allowResolution && win.openMenu === "DisplayModes")
            win.closeAll()
        win.showNowPlaying = win.pref("menu-bar-now-playing", true)
        win.showA11y = win.pref(
            "menu-bar-accessibility-shortcuts", false)
        // Nearby Sharing icon: Menu Bar check OR General >
        // Nearby Sharing & Continuity > Show in menu bar.
        win.showNearby = win.pref(
            "menu-bar-airdrop-nearby-sharing", false)
            || win.pref("handoff-menu-bar", false)
        win.autoHideMode = win.prefStr(
            "menu-bar-automatically-hide-and-show-the-menu-bar",
            "Never")
        if (win.autoHideMode === "Never") win.barRevealed = false
        win.showStage = win.pref("menu-bar-stage-manager", false)
        win.showMirror = win.pref("menu-bar-screen-mirroring", false)
        win.showBackup = win.pref(
            "menu-bar-time-machine-backup", false)
        win.showInputMenu = win.pref(
            "keyboard-show-input-menu-in-menu-bar", false)
        win.showDictation = win.pref("keyboard-dictation", false)
        var layouts = ShellPrefs.inputLayouts().split(",")
        win.inputLayoutCode = layouts.length > 0
            && layouts[0].trim() !== ""
            ? layouts[0].trim().toUpperCase() : ""
        // Fast-user style: Lock Screen/Users key wins, the older
        // Menu Bar key is the migration fallback.
        win.fastUserStyle = win.prefStr(
            "lock-screen-fast-user-switching-menu",
            win.prefStr("menu-bar-fast-user-switching-menu", "Off"))
        win.fastUserWhen = win.prefStr(
            "menu-bar-show-when-active", "When Active")
        win.fastUserEnabled = win.pref(
            "lock-screen-show-fast-user-switching-menu", true)
        win.clockStyle = win.prefStr("menu-bar-clock-style", "Glass")
        // Accessibility > Reduce flashing lights wins over the
        // flashing-separators choice.
        win.clockFlash = win.pref(
            "menu-bar-flash-the-time-separators", false)
            && !Theme.reduceFlashing
        win.clock24h = win.pref("datetime-24-hour-time", false)
        win.clockDateFormat = win.prefStr("datetime-date-format",
                                          "d MMM")
        win.refreshClockItem()
        // refreshPrefs runs on every shared-store write; the
        // clock only needs a re-tick + timer restart when a
        // clock-shaping value actually changed. Restarting the
        // minute timer on unrelated writes also kept pushing
        // its alignment around for nothing.
        var secondMode = win.clockSeconds || win.clockFlash
            || (win.clockItemVisible && win.clockItemRunning)
        var clockSig = [secondMode, win.clockDate, win.clockDay,
                        win.clock24h, win.clockDateFormat,
                        win.clockStyle].join("|")
        if (clockSig !== win.clockSig) {
            win.clockSig = clockSig
            clock.tick()
            clockTimer.interval = secondMode
                ? 1000 : 60050 - (Date.now() % 60000)
            clockTimer.restart()
        }
    }
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() { win.refreshPrefs() } }
    // Panel data cache: display modes land async now
    // (System.displayModes is a cache read); refill the
    // open Display menu when the probe lands.
    Connections { target: System
                  function onPanelDataChanged() {
                      if (win.openMenu === "DisplayModes") {
                          win.displayModeItems
                              = System.displayModeList
                          win.rebuildShownItems() } } }
    // Reduce-flashing is applied to Theme by Main.qml on the same
    // watcher; re-read once it lands so the clock gate is exact.
    Connections { target: Theme
                  function onReduceFlashingChanged() {
                      win.refreshPrefs() } }
    Component.onCompleted: { win.refreshTitles()
                             win.refreshPrefs() }
    // Submenu (mac grammar: only where a real choice group exists --
    // Appearance, Panels). Hover/Right opens, Left/Esc closes first.
    property var submenu: []
    property string submenuFor: ""
    property int submenuForIndex: -1
    property int subHighlight: -1
    property int subHighlightRow: 0
    onSubHighlightChanged: { if (win.subHighlight >= 0)
                               win.subHighlightRow = win.subHighlight
                             win.ensureSubHighlightVisible() }
    property real submenuY: 32
    // Never-activated guard (Lane A Dec 22, same root as the
    // panels): the bar is KeyboardInteractivityNone while idle,
    // so the opening title click lands unfocused and activation
    // after the OnDemand flip is not guaranteed. Closing on ANY
    // focus loss made Vision/Files menus flash/dead when KWin
    // deactivated on click release. Only a menu that WAS active,
    // past a 600ms open grace, focus-loss closes; otherwise the
    // title toggle / click-away / Esc close it.
    property bool _menuWasActive: false
    property double _menuOpenedAtMs: 0
    onOpenMenuChanged: {
                         // Single overlay owner (ShellState): opening
                         // or tracking a menu closes panel/desktop/
                         // Dock context first, in this same stack,
                         // before any frame can show two overlays.
                         if (win.openMenu !== "")
                             ShellState.claimOverlay("menu")
                         else ShellState.releaseOverlay("menu")
                         // Stale pending submenu state never survives
                         // a switch/close: a hover queued in menu A
                         // used to fire inside menu B (wrong rows/Y),
                         // and the close timer could clear B's fresh
                         // submenu (Dec 23 audit candidate 5).
                         submenuOpenTimer.stop()
                         submenuCloseTimer.stop()
                         win.pendingSubmenuItem = null
                         win.pendingSubmenuIndex = -1
                         win.pendingSubmenuOwner = ""
                         win.publishRects(); win.trackRects()
                         if (win.openMenu !== "") {
                             win.lastMenu = win.openMenu
                             win._menuWasActive = win.active
                             win._menuOpenedAtMs = Date.now() }
                         win.submenu = []; win.submenuFor = ""; win.submenuForIndex = -1
                         win.subHighlight = -1; win.typeBuffer = ""
                         // Snapshot rows for the newly shown menu.
                         // On close keep the snapshot: shownMenu
                         // falls back to lastMenu and the same rows
                         // render through the exit fade, with no
                         // delegate churn from focus flips.
                         if (win.openMenu !== "")
                             win.rebuildShownItems()
                         if (win.openMenu === ""
                                 && win._titlesRefreshPending) {
                             win._titlesRefreshPending = false
                             win.refreshTitles() } }
    onSubmenuChanged: { win.trackRects()
                        if (win.submenu.length > 0)
                            win.lastSubmenu = win.submenu }
    // Menu rows build on first open; no idle prewarm
    // (panel rebuild Dec 22).
    function itemY(items, idx) {
        var y = 0
        for (var i = 0; i < idx && i < items.length; ++i)
            y += items[i].sep ? 9 : 28
        return y
    }
    // F2/F3: keyboard highlight must never walk off-fold.
    function ensureHighlightVisible() {
        if (win.highlight < 0 || !menuFlick) return
        var top = win.itemY(win.shownItems, win.highlight)
        var bot = top + 28, vh = menuFlick.height
        if (vh <= 0) return
        if (top < menuFlick.contentY) menuFlick.contentY = top
        else if (bot > menuFlick.contentY + vh)
            menuFlick.contentY = bot - vh
    }
    function ensureSubHighlightVisible() {
        if (win.subHighlight < 0 || !subFlick) return
        var top = win.itemY(win.shownSubmenu, win.subHighlight)
        var bot = top + 28, vh = subFlick.height
        if (vh <= 0) return
        if (top < subFlick.contentY) subFlick.contentY = top
        else if (bot > subFlick.contentY + vh)
            subFlick.contentY = bot - vh
    }
    function openSubmenu(item, idx) {
        win.submenu = item.submenu || []
        win.submenuFor = item.label || ""
        win.submenuForIndex = idx
        win.subHighlight = -1
        win.submenuY = 32 + 6 + win.itemY(win.shownItems, idx)
    }
    function openSubmenuFor(label) {
        var items = win.itemsFor(win.openMenu)
        for (var i = 0; i < items.length; ++i)
            if (items[i].label === label && items[i].submenu) {
                win.highlight = i; win.openSubmenu(items[i], i); return
            }
    }
    function closeAll() { win.openMenu = ""; win.highlight = -1
                          win.titlePillShown = false
                          submenuOpenTimer.stop()
                          submenuCloseTimer.stop()
                          win.pendingSubmenuItem = null
                          win.pendingSubmenuIndex = -1
                          win.pendingSubmenuOwner = "" }
    // Hover intent: opening waits a beat (sweeping across rows does
    // not flash submenus), closing grants diagonal-travel grace.
    // Keyboard open (Right/Return) stays instant via openSubmenu.
    // Pending state carries its owning menu id and is cleared on
    // every switch/close (onOpenMenuChanged + closeAll), and the
    // zero-delay open is deferred with Qt.callLater: firing
    // the open timer synchronously inside a row's onEntered
    // rebuilt submenu delegates inside that handler --
    // the delegate-destruction crash family (Dec 23 audit).
    property var pendingSubmenuItem: null
    property int pendingSubmenuIndex: -1
    property string pendingSubmenuOwner: ""
    function _firePendingSubmenu() {
        if (win.pendingSubmenuItem && win.openMenu !== ""
                && win.pendingSubmenuOwner === win.openMenu)
            win.openSubmenu(win.pendingSubmenuItem,
                            win.pendingSubmenuIndex) }
    Timer { id: submenuOpenTimer; interval: Theme.submenuOpenMs
        onTriggered: win._firePendingSubmenu() }
    Timer { id: submenuCloseTimer; interval: Theme.submenuCloseMs
        onTriggered: { win.submenu = []; win.submenuFor = ""; win.submenuForIndex = -1
                       win.subHighlight = -1 } }
    function hoverSubmenu(item, idx) {
        if (item.enabled === false) return
        submenuCloseTimer.stop()
        if (win.submenuForIndex === idx) return
        win.pendingSubmenuItem = item; win.pendingSubmenuIndex = idx
        win.pendingSubmenuOwner = win.openMenu
        if (Theme.submenuOpenMs === 0)
            Qt.callLater(function() { win._firePendingSubmenu() })
        else submenuOpenTimer.restart() }
    function hoverNoSubmenu() {
        submenuOpenTimer.stop(); win.pendingSubmenuItem = null
        win.pendingSubmenuIndex = -1; win.pendingSubmenuOwner = ""
        if (win.submenu.length > 0) submenuCloseTimer.restart() }

    // No Undo/Redo in the menu bar (Pratik Dec 19): strip them
    // from app-published menus too, collapsing separators the
    // removal leaves leading, doubled or trailing. Items keep
    // their own fields (dbusId/action), so dispatch is intact;
    // keyboard undo inside apps is untouched.
    function withoutUndoRedo(items) {
        var out = []
        for (var i = 0; i < items.length; ++i) {
            var it = items[i]
            var label = String(it.label || "").replace(/\u2026$/, "")
            if (label === "Undo" || label === "Redo") continue
            if (it.sep && (out.length === 0
                           || out[out.length - 1].sep)) continue
            out.push(it)
        }
        while (out.length > 0 && out[out.length - 1].sep) out.pop()
        return out
    }
    // Round 2 B: EVERY menu row carries a leading glyph
    // (desktop/Apple/Notes/Preview menus on camera), label
    // column aligned even where mac leaves a row glyph-less.
    // One MacTahoe family via GlassIcon; hover inverts glyph
    // + text together on the accent pill. Explicit item.glyph
    // wins; dbusmenu/app rows fall back by label keywords.
    function glyphFor(item) {
        if (!item || item.sep) return ""
        if (item.glyph) return item.glyph
        var a = item.action || "", l = (item.label || "").toLowerCase()
        var byAction = { "about": "info", "settings": "gear",
            "settings-displays": "display", "store": "store",
            "files": "folder", "terminal": "terminal",
            "lock": "lock", "sleep": "night", "restart": "refresh",
            "shutdown": "power", "logout": "user",
            "force-quit": "x", "search": "search",
            "launcher": "grid", "controls": "control-centre",
            "notifications": "bell", "widgets": "widgets",
            "close-panels": "x", "reload-apps": "refresh",
            "focus-on": "focus", "focus-1h": "clock",
            "focus-evening": "night", "focus-settings": "focus",
            "appearance": "appearance",
            "appearance-light": "sun", "appearance-dark": "night" }
        if (byAction[a]) return byAction[a]
        if (a.indexOf("recent:") === 0) return "recents"
        if (a.indexOf("display-mode:") === 0) return "display"
        if (a === "app:about") return "info"
        if (a === "app:close") return "x"
        if (a === "app-settings") return "gear"
        // Files/Finder verbs (Go + View + File): explicit, so
        // no row falls through to a blank placeholder slot
        // (batch2 Go "..." dots; "as Icons/List/Columns/
        // Gallery", Select All, Get Info, Duplicate were
        // still unmapped and rendered an empty glyph box).
        var byAppAction = {
            "app:go-back": "chevron-left",
            "app:go-forward": "chevron-right",
            "app:go-home": "home", "app:go-desktop": "display",
            "app:go-documents": "file",
            "app:go-downloads": "download",
            "app:go-applications": "grid",
            "app:go-computer": "display",
            "app:go-to-folder": "folder-open",
            "app:go-trash": "trash",
            "app:view-icons": "grid", "app:view-list": "list",
            "app:view-columns": "columns",
            "app:view-gallery": "gallery",
            "app:hidden": "eye-off", "app:inspector": "sidebar",
            "app:dual-pane": "columns",
            "app:new-folder": "folder", "app:new-tab": "file-plus",
            "app:new-window": "app-window", "app:open": "folder-open",
            "app:info": "info", "app:duplicate": "duplicates",
            "app:trash": "trash", "app:cut": "edit",
            "app:copy": "copy", "app:paste": "paste",
            "app:select-all": "check", "app:undo": "undo",
            "app:redo": "redo", "app:find": "search",
            "app:split-right": "split-right",
            "app:split-below": "split-below",
            "app:minimise": "minus", "app:zoom": "expand",
            "app:fullscreen": "expand", "app:hide": "eye-off",
            "app:search": "search" }
        if (byAppAction[a]) return byAppAction[a]
        var words = [["about", "info"], ["settings", "gear"],
            ["store", "store"], ["recent", "recents"],
            ["quit", "x"], ["close", "x"], ["lock", "lock"],
            ["sleep", "night"], ["restart", "refresh"],
            ["shut down", "power"], ["log out", "user"],
            ["hide", "eye-off"], ["minimise", "minus"],
            ["minimize", "minus"], ["zoom", "expand"],
            ["full screen", "expand"], ["cut", "edit"],
            ["copy", "copy"], ["paste", "paste"],
            ["search", "search"], ["find", "search"],
            ["open", "folder-open"], ["new", "file-plus"],
            ["save", "save"], ["print", "printer"],
            ["share", "share"], ["delete", "trash"],
            ["trash", "trash"], ["help", "help"],
            ["report", "warning"], ["appearance", "appearance"],
            ["light", "sun"], ["dark", "night"],
            ["panel", "sidebar"], ["window", "app-window"],
            ["view", "eye"], ["sort", "sort"],
            ["folder", "folder"], ["file", "file"],
            ["bookmark", "star"], ["history", "clock"],
            ["tab", "app-window"], ["developer", "terminal"],
            ["console", "terminal"], ["debug", "warning"],
            ["play", "play"], ["pause", "pause"],
            ["volume", "sound"], ["mute", "sound-mute"],
            ["subtitle", "lyrics"], ["call", "mic"],
            ["message", "mail"], ["reply", "mail"],
            ["archive", "archive"], ["layer", "collections"],
            ["filter", "filter"], ["macro", "terminal"],
            ["spelling", "check"], ["screenshot", "camera"],
            ["overlay", "app-window"], ["record", "camera"],
            ["back", "chevron-left"], ["forward", "chevron-right"],
            ["home", "home"], ["desktop", "display"],
            ["document", "file"], ["download", "download"],
            ["application", "grid"], ["computer", "display"],
            ["as icons", "grid"], ["as list", "list"],
            ["as columns", "columns"], ["as gallery", "gallery"],
            ["hidden", "eye-off"], ["inspector", "sidebar"],
            ["select all", "check"], ["get info", "info"],
            ["duplicate", "duplicates"]]
        for (var i = 0; i < words.length; ++i)
            if (l.indexOf(words[i][0]) >= 0) return words[i][1]
        return ""
    }
    function itemsFor(name) {
        if (name === "DisplayModes") {
            var items = win.displayModeError !== ""
                ? [{ label: win.displayModeError,
                     enabled: false, detail: "" }] : []
            if (win.displayModeItems.length === 0)
                items = items.concat([
                    { label: "No display modes available",
                      enabled: false, detail: "" }])
            items = items.concat(win.displayModeItems.map(m => ({
                label: m.label, checked: m.current,
                action: "display-mode:" + m.output + ":" + m.id })))
            return items.concat([{ sep: true },
                { label: "Display Settings…",
                  action: "settings-displays" }])
        }
        if (name === "Focus") return [
            { label: Notifications.focusModeName !== ""
                     ? Notifications.focusModeName : "Focus",
              enabled: false, detail: Notifications.focusMode
                     ? "On" : "Off" },
            { sep: true },
            { label: "On", action: "focus-on",
              checked: Notifications.focusMode },
            { label: "For 1 hour", action: "focus-1h" },
            { label: "Until this evening", action: "focus-evening" },
            { sep: true },
            { label: "Focus Settings…", action: "focus-settings" } ]
        if (name === "Vision") {
            var recent = Apps.recentApps().map(a => ({
                label: a.name, action: "recent:" + a.exec }))
            if (recent.length === 0)
                recent = [{ label: "No Recent Items",
                            enabled: false, detail: "" }]
            var user = ShellPrefs.userFullName() !== ""
                ? ShellPrefs.userFullName() : System.userName
            // A failed logout/restart/shutdown/sleep says so
            // here too (the lock surface carries it while
            // locked; this is the no-PAM / after-unlock copy).
            var notice = System.sessionActionMessage !== ""
                ? [{ label: System.sessionActionMessage,
                     enabled: false, detail: "" }, { sep: true }]
                : []
            return notice.concat([
            { label: "About Vision", action: "about" },
            { sep: true },
            { label: "Settings…", action: "settings" },
            { label: "Store", action: "store" },
            { sep: true },
            { label: "Recent Items", submenu: recent },
            { sep: true },
            { label: "Force Quit…", action: "force-quit" },
            { sep: true },
            { label: "Lock Screen", action: "lock" },
            { label: "Sleep", action: "sleep" },
            { label: "Restart…", action: "restart" },
            { label: "Shut Down…", action: "shutdown" },
            { sep: true },
            { label: "Log Out " + user + "…", action: "logout" } ])
        }
        if (name === "__app__") {
            // mac app menu, only what exists (Pratik Dec 20: jo
            // hai wahi). Glass apps handle About/Settings/Hide/
            // Quit in GlassWindow; desktop Files launches for
            // real (focusedapp.cpp), Hide/Quit disabled like
            // Quit Finder. A foreign app exports no About/
            // Settings to us, so those rows do not exist for it
            // -- Hide (real KWin minimise) and Quit (real KWin
            // close) are the whole foreign app menu. A published
            // menu whose title collided with Vision/the app name
            // (deduped out of the bar by refreshTitles) merges
            // its real items in here, label/action-deduped
            // against the rows above, so dedupe loses nothing.
            var base = FocusedApp.isForeign ? [
            { label: "Hide " + FocusedApp.appName, action: "app:hide" },
            { label: "Quit " + FocusedApp.appName,
              action: "app:close" } ] : [
            { label: "About " + FocusedApp.appName,
              action: "app:about" },
            { sep: true },
            { label: FocusedApp.appName + " Settings…",
              action: "app-settings" },
            { sep: true },
            { label: "Hide " + FocusedApp.appName, action: "app:hide",
              enabled: FocusedApp.isGlass,
              detail: FocusedApp.isGlass ? "" : "No window" },
            { label: "Quit " + FocusedApp.appName, action: "app:close",
              enabled: FocusedApp.isGlass,
              detail: FocusedApp.isGlass ? "" : "No window" } ]
            var appKey = win._titleKey(FocusedApp.appName)
            var have = {}
            for (var b = 0; b < base.length; ++b) {
                if (base[b].label)
                    have["l:" + base[b].label.toLowerCase()] = true
                if (base[b].action)
                    have["a:" + base[b].action] = true
            }
            var extra = []
            var published = FocusedApp.menus
            for (var m = 0; m < published.length; ++m) {
                var key = win._titleKey(published[m].title)
                if (key !== appKey && key !== "vision") continue
                var rows = win.withoutUndoRedo(published[m].items || [])
                for (var r = 0; r < rows.length; ++r) {
                    var row = rows[r]
                    if (!row.label) continue
                    var lk = "l:" + String(row.label).trim()
                                 .toLowerCase()
                    // dbusmenu rows all share app:dbusmenu;
                    // only app:<verb> actions dedupe by action.
                    var ak = row.action
                             && row.action !== "app:dbusmenu"
                             ? "a:" + row.action : ""
                    if (have[lk] || (ak && have[ak])) continue
                    have[lk] = true
                    if (ak) have[ak] = true
                    extra.push(row)
                }
            }
            return extra.length > 0
                   ? base.concat([{ sep: true }], extra) : base
        }
        // App-published menu: id is "menu:<title>", looked up by
        // exact published title. Titles colliding with Vision/
        // the app name never reach here (refreshTitles dedupes
        // them into the app menu above).
        var menuTitle = name.indexOf("menu:") === 0
                        ? name.substring(5) : name
        var focused = FocusedApp.menus
        for (var i = 0; i < focused.length; ++i)
            if (focused[i].title === menuTitle) {
                var items = focused[i].items
                // Older Files processes may republish app actions. Keep
                // Close Window (also app:close) as a genuine File command.
                if (!FocusedApp.isForeign && win._titleKey(FocusedApp.appName) === "files")
                    items = items.filter(function(row) {
                        return row.action !== "app:about" && row.action !== "app:hide"
                            && row.action !== "app:quit"
                            && !/^(about|hide|quit) files$/.test(win._titleKey(row.label))
                    })
                return win.withoutUndoRedo(items)
            }
        name = menuTitle
        if (name === "File") return [
            { label: "Open Files", action: "files" },
            { label: "Open Terminal", action: "terminal" },
            { label: "Open Launcher", action: "launcher" },
            { sep: true },
            { label: "Reload App List", action: "reload-apps" } ]
        if (name === "Edit") return [
            { label: "Search…", action: "search" } ]
        if (name === "View") return [
            { label: "Panels", submenu: [
                { label: "Search", action: "search",
                  checked: ShellState.searchOpen },
                { label: "Launcher", action: "launcher",
                  checked: ShellState.launcherOpen },
                { label: "Control Centre", action: "controls",
                  checked: ShellState.controlCentreOpen },
                { label: "Notification Centre", action: "notifications",
                  checked: ShellState.notificationsOpen },
                { label: "Widgets", action: "widgets",
                  checked: ShellState.widgetsOpen } ] },
            { sep: true },
            { label: "Light Appearance", action: "appearance",
              checked: Theme.light } ]
        if (name === "Window") {
            // Fallback only (FocusedApp always publishes a real
            // Window menu): same real verbs, never placeholders.
            var winReal = FocusedApp.isGlass || FocusedApp.isForeign
            return [
            { label: "Minimise", action: "app:minimise",
              enabled: winReal, detail: winReal ? "" : "No window" },
            { label: "Zoom", action: "app:zoom",
              enabled: winReal, detail: winReal ? "" : "No window" },
            { label: "Full Screen", action: "app:fullscreen",
              enabled: winReal, detail: winReal ? "" : "No window" },
            { sep: true },
            { label: "Close Window", action: "app:close",
              enabled: winReal, detail: winReal ? "" : "No window" } ]
        }
        if (name === "Help") return [
            { label: "About Vision", action: "about" },
            { label: "Search Actions…", action: "search" } ]
        return []
    }
    // app:* actions belong to the focused app (menu compat layer):
    // FocusedApp.invokeAction strips the prefix and dispatches it
    // directed to the verified, focus-bound publisher connection
    // (MenuAction; refused when none is bound -- never broadcast).
    // GlassWindow handles close/minimise/zoom/fullscreen/
    // back/undo/redo/about + standard edit actions itself, the rest
    // arrive as menuAction. dbusmenu items carry their dbusId.
    // (polish8: run() previously dropped every app:* action,
    // so File/Edit/Window menu clicks did nothing at all.)
    property double _lastRunAt: 0
    function run(action, dbusId) {
        if (ShellState.locked) return
        win._lastRunAt = Date.now()
        if (action && action.startsWith("display-mode:")) {
            var parts = action.split(":")
            if (System.setDisplayMode(parts[1], parts[2])) {
                win.displayModeError = ""
                win.closeAll()
            } else {
                // Stay open and say so; the checkmark re-reads
                // from kscreen, never from the click.
                win.displayModeError = "Couldn't change resolution"
                win.displayModeItems = System.displayModes()
            }
            return
        }
        win.openMenu = ""; win.highlight = -1
        // Restart/Shut Down/Log Out: the Mac system dialog
        // confirms (Dec 23), not an inline menu row. The
        // dialog owns countdown + lock-first execution.
        if (action === "restart" || action === "shutdown"
                || action === "logout") {
            ShellState.requestSystemDialog(action)
            return
        }
        if (action === "about") Apps.launchExec("glass-about")
        else if (action === "settings") Apps.launchExec("glass-settings")
        else if (action === "settings-displays")
            Apps.launchExec("glass-settings --pane=Displays")
        else if (action === "store") Apps.launchExec("glass-store")
        else if (action === "files") Apps.launchExec("glass-files")
        else if (action === "terminal") Apps.launchExec("glass-terminal")
        else if (action === "lock") ShellState.requestLock()
        else if (action === "sleep")
            // Sleep is immediate (Mac grammar); restart/
            // shutdown/logout confirmed in SystemDialog.
            // Lock first (batch25 P1-A), then the checked
            // sessionAction after the lock paints (lockThen):
            // logout via logoutSession's logind TerminateSession
            // with the real id (never loginctl terminate-session
            // self, which logind rejects), restart/shutdown/
            // sleep via systemctl with the exit status checked
            // and failure surfaced on the lock -- never a
            // silent return to an unlocked desktop.
            win.lockThen(action)
        else if (action === "force-quit")
            Apps.launchExec("glass-monitor")
        else if (action && action.startsWith("recent:")) {
            // Recent Items only ever launch an exec the shell
            // itself recorded as recent (Apps.recentApps). A
            // recent:<anything> action arriving from anywhere
            // else -- e.g. a published menu -- is never run:
            // no sh -c, no arbitrary command from a menu row.
            var target = action.substring(7)
            var recents = Apps.recentApps()
            for (var i = 0; i < recents.length; ++i)
                if (recents[i].exec === target) {
                    Apps.launchExec(target); break }
        }
        else if (action === "focus-on")
            Notifications.setFocusMode(!Notifications.focusMode)
        else if (action === "focus-1h")
            Notifications.setFocusForMinutes(60)
        else if (action === "focus-evening") {
            var now = new Date(), eve = new Date(now)
            eve.setHours(18, 0, 0, 0)
            if (eve <= now) eve.setDate(eve.getDate() + 1)
            Notifications.setFocusForMinutes(
                Math.max(1, Math.round((eve - now) / 60000))) }
        else if (action === "focus-settings")
            Apps.launchExec("glass-settings --pane=Focus")
        else if (action === "search") ShellState.toggleSearch()
        else if (action === "launcher") ShellState.toggleLauncher()
        else if (action === "controls") ShellState.toggleControlCentre()
        else if (action === "notifications") ShellState.toggleNotifications()
        else if (action === "widgets") ShellState.toggleWidgets()
        else if (action === "close-panels") ShellState.closeOverlays()
        else if (action === "reload-apps") Apps.reload()
        else if (action === "app-settings")
            // "<App> Settings…": route to the focused app like
            // About/Hide/Quit (GlassWindow opens the app's own
            // settings or the honest no-settings dialog). This
            // branch was missing, so the item was dead for
            // every app (polish round 2 P1).
            FocusedApp.invokeAction("app:settings",
                                    dbusId === undefined ? -1 : dbusId)
        else if (action && action.startsWith("app:"))
            FocusedApp.invokeAction(action,
                                    dbusId === undefined ? -1 : dbusId)
        else if (["close", "undo", "redo", "cut", "copy", "paste",
                  "select-all", "minimise", "zoom", "fullscreen",
                  "hide"].indexOf(action) >= 0)
            // Belt and braces: an app that still publishes bare
            // standard verbs (pre-fix GlassWindow defaults) gets
            // them routed to itself instead of dropped. "about"
            // is NOT remapped: bare about is the Vision menu's
            // About Vision; app About is always app:about.
            FocusedApp.invokeAction("app:" + action,
                                    dbusId === undefined ? -1 : dbusId)
        else if (action === "appearance"
                 || action === "appearance-light"
                 || action === "appearance-dark") {
            Theme.light = action === "appearance" ? !Theme.light
                        : action === "appearance-light"
            ShellPrefs.setAppearanceLight(Theme.light)
        }
    }
    function moveHighlight(dir) {
        var inSub = win.submenu.length > 0
        var items = inSub ? win.submenu : win.shownItems
        if (items.length === 0) return
        var i = inSub ? win.subHighlight : win.highlight
        var found = false
        for (var step = 0; step < items.length; ++step) {
            i = (i + dir + items.length) % items.length
            if (!items[i].sep && items[i].enabled !== false) {
                found = true; break }
        }
        if (!found) i = -1 // all disabled/separators: no highlight
        if (inSub) win.subHighlight = i; else win.highlight = i
    }
    // Home/End jump to the first/last usable row (mac menu
    // grammar); arrows alone made long dbusmenu menus a trudge.
    function jumpHighlight(toEnd) {
        var inSub = win.submenu.length > 0
        var items = inSub ? win.submenu : win.shownItems
        for (var step = 0; step < items.length; ++step) {
            var i = toEnd ? items.length - 1 - step : step
            if (!items[i].sep && items[i].enabled !== false) {
                if (inSub) win.subHighlight = i
                else win.highlight = i
                return
            }
        }
    }
    // Type-ahead (mac menu grammar): typing "set" highlights
    // Settings…; the buffer decays after a pause, and pressing
    // the same letter repeatedly cycles its matches instead of
    // searching for "sss". Disabled rows and separators skip.
    property string typeBuffer: ""
    property double typeLastAt: 0
    function typeAhead(ch) {
        var now = Date.now()
        if (now - win.typeLastAt > 800) win.typeBuffer = ""
        win.typeLastAt = now
        win.typeBuffer += ch
        var buf = win.typeBuffer
        var cycle = buf.length > 1
        for (var k = 1; k < buf.length; ++k)
            if (buf.charAt(k) !== buf.charAt(0)) cycle = false
        var needle = cycle ? buf.charAt(0) : buf
        var inSub = win.submenu.length > 0
        var items = inSub ? win.submenu : win.shownItems
        var start = (inSub ? win.subHighlight : win.highlight)
        // A fresh multi-letter search includes the current row;
        // cycling / a first letter moves to the NEXT match.
        if (!(buf.length > 1 && !cycle)) start += 1
        for (var step = 0; step < items.length; ++step) {
            var i = (start + step + items.length) % items.length
            var it = items[i]
            if (it.sep || it.enabled === false || !it.label) continue
            if ((it.labelLower || it.label.toLowerCase())
                    .indexOf(needle) === 0) {
                if (inSub) win.subHighlight = i
                else win.highlight = i
                return
            }
        }
    }
    // Menu-title toggle shared by the title MouseArea and its
    // Accessible press (the bar takes no keyboard while idle,
    // so the press action is the screen-reader route in).
    function toggleTitle(name, x, hovered, width) {
        if (ShellState.locked) return
        if (win.openMenu === name) {
            win.closeAll()
            win.titlePillShown = hovered
        } else if (win.itemsFor(name).length > 0) {
            var ti = win.titleItemFor(name)
            var ax = ti ? ti.mapToItem(null, 0, 0).x : 12 + x
            win.openMenu = name
            win.menuX = ax
            win.highlight = -1
            if (width) { win.titlePillX = ax
                         win.titlePillW = width
                         win.titlePillShown = true }
        }
    }
    // F1 mac press-drag-release: press opens, drag tracks the
    // row under the pointer, release on a row activates it,
    // release on the bar keeps the menu open, release outside
    // dismisses. The click that follows an opening press is
    // suppressed once so it cannot toggle the menu shut.
    property bool _suppressTitleClick: false
    property bool _dragTracking: false
    function pressTitle(id, x, hovered, width) {
        win._suppressTitleClick = false
        if (ShellState.locked) return
        if (Date.now() - win._lastRunAt < 300) return
        if (win.openMenu !== id
                && win.itemsFor(id).length > 0) {
            win.toggleTitle(id, x, hovered, width)
            win._suppressTitleClick = true
            win._dragTracking = true
        }
    }
    function _rowIndexAt(gx, gy) {
        if (gx < menuPanel.x || gx > menuPanel.x + menuPanel.width
                || gy < 32 || gy > 32 + menuPanel.height)
            return -2
        var y = gy - 32 - 6 + menuFlick.contentY
        for (var i = 0; i < win.shownItems.length; ++i) {
            var h = win.shownItems[i].sep ? 9 : 28
            if (y < h) return i
            y -= h
        }
        return -1
    }
    function dragTitle(titleItem, mouse) {
        if (!win._dragTracking || win.openMenu === "") return
        var g = titleItem.mapToItem(null, mouse.x, mouse.y)
        var i = win._rowIndexAt(g.x, g.y)
        if (i >= 0 && !win.shownItems[i].sep
                && win.shownItems[i].enabled !== false)
            win.highlight = i
    }
    function releaseTitle(titleItem, mouse) {
        if (!win._dragTracking) return
        win._dragTracking = false
        var g = titleItem.mapToItem(null, mouse.x, mouse.y)
        if (g.y < 32) return // released on bar: stay open
        var i = win._rowIndexAt(g.x, g.y)
        if (i === -2) { win.closeAll(); return }
        if (i < 0) return
        var it = win.shownItems[i]
        if (it.sep || it.enabled === false) return
        if (it.submenu) win.openSubmenu(it, i)
        else if (it.action) win.run(it.action, it.dbusId)
    }
    function pageHighlight(dir) {
        var inSub = win.submenu.length > 0
        var items = inSub ? win.submenu : win.shownItems
        if (items.length === 0) return
        var page = Math.max(1, Math.floor(
            (inSub ? subFlick.height : menuFlick.height) / 28))
        var i = inSub ? win.subHighlight : win.highlight
        var target = Math.max(0, Math.min(items.length - 1,
                                          i + dir * page))
        for (var step = 0; step < items.length; ++step) {
            var j = target + (step % 2 === 0 ? step / 2
                                             : -(step + 1) / 2)
            if (j < 0 || j >= items.length) continue
            if (!items[j].sep && items[j].enabled !== false) {
                if (inSub) win.subHighlight = j
                else win.highlight = j
                return
            }
        }
    }
    function typeBackspace() {
        if (win.typeBuffer.length > 0)
            win.typeBuffer = win.typeBuffer.slice(0, -1)
        win.typeLastAt = Date.now()
    }
    // Open a title by id anchored under THAT title, wherever it
    // sits in the row. QA/harness paths used to hardcode an x
    // (64/74, the app-menu spot), so opening Go rendered its
    // panel under Vision/Files at the left (batch10 P1) even
    // though real clicks/hover/keyboard all anchor via
    // 12 + title.x. Look the delegate up by its model id --
    // never guess a pixel offset for a title.
    function titleItemFor(id) {
        for (var i = 0; i < titleRow.children.length; ++i) {
            var c = titleRow.children[i]
            if (c && c.modelData && c.modelData.id === id) return c
        }
        return null
    }
    function openTitleById(id) {
        var item = win.titleItemFor(id)
        if (!item) return false
        if (win.openMenu !== id)
            win.toggleTitle(id, item.x, true, item.width)
        return true
    }
    function toggleVisionMenu() {
        if (ShellState.locked) return
        if (win.openMenu === "Vision") win.closeAll()
        else { win.menuX = win.width - 260
               win.openMenu = "Vision"
               win.highlight = -1 }
    }
    function toggleFocusMenu(icon) {
        if (ShellState.locked) return
        if (win.openMenu === "Focus") { win.closeAll(); return }
        var pt = icon.mapToItem(barContent, 0, 0)
        win.menuX = pt.x + icon.width - 264
        win.highlight = -1
        win.openMenu = "Focus"
    }
    function toggleDisplayModes(icon) {
        if (ShellState.locked) return
        if (!win.allowResolution) {
            ShellState.toggleControlCentre(); return
        }
        if (win.openMenu === "DisplayModes") {
            win.closeAll(); return
        }
        win.displayModeError = ""
        win.displayModeItems = System.displayModes()
        var pt = icon.mapToItem(barContent, 0, 0)
        win.menuX = pt.x + icon.width - 264
        win.highlight = -1
        win.openMenu = "DisplayModes"
    }
    // Dwell control (Theme.dwellControl, live): titles, status
    // items and menu/submenu rows were the bar's click-only
    // controls. One shared area instead of ~25 copies of the
    // PillButton/NotificationCard pattern: resting 1.2 s fires
    // dwellActivated() through the SAME call as the site's
    // onClicked / Accessible press, moving >8 px restarts the
    // pause, leaving cancels, once per entry, 2 px progress bar
    // along the foot. Sites keep their own entered grammar
    // (title tracking, row highlight/submenu hover) through the
    // forwarded entered() signal.
    // dwellArmed is the per-site guard, re-checked when the pause
    // finishes and cancelling it the moment it drops: menu rows
    // arm only while their menu (submenu) is open and the row is
    // enabled, so a pause can never fire into a closed menu;
    // titles / fast-user / Display arm only when dwell would
    // OPEN their menu -- hover already tracks an open menu onto
    // the title under the pointer, and resting there must not
    // toggle it shut. Nothing fires while locked, and locking
    // (or switching dwell off) cancels a pause mid-flight. A
    // physical press supersedes the pause for that entry, so a
    // click followed by a rest cannot toggle twice.
    // Root is an Item wrapping the MouseArea, not a MouseArea
    // with handler children: on Qt 6.4 ANY PointerHandler child
    // (Hover/Tap/Wheel) flips its parent MouseArea to AllButtons
    // and overrides acceptedButtons, so right/middle clicks fired
    // the primary action at ~27 sites (testing419 F1; probe:
    // bare MouseArea acceptedButtons=1, +any handler=134217727,
    // re-asserting in onCompleted/onChanged does not stick).
    // Handlers therefore sit on the Item beside the MouseArea,
    // and clicked/wheel/entered are forwarded signals with the
    // same site grammar (onClicked/onWheel/onEntered/enabled/
    // acceptedButtons/dwellArmed/dwellBarColor).
    component DwellArea: Item {
        id: dwellArea
        // F5: parent carries the Accessible.Button; the area and
        // its progress bar are AT noise unnamed under it.
        Accessible.ignored: true
        property bool dwellArmed: true
        property color dwellBarColor: Theme.focusRing
        signal dwellActivated()
        signal clicked(var mouse)
        signal pressed(var mouse)
        signal released(var mouse)
        signal positionChanged(var mouse)
        signal wheel(var wheel)
        signal entered()
        signal exited()
        property alias acceptedButtons: dwellMouse.acceptedButtons
        property alias cursorShape: dwellMouse.cursorShape
        readonly property alias containsMouse: dwellMouse.containsMouse
        property real dwellProgress: 0
        property bool dwellDone: false
        property real dwellX: 0
        property real dwellY: 0
        // F2: hover ignores enabled/ancestor opacity in the old
        // HoverHandler form, so a disabled/faded-out area still
        // dwell-fired. Gate start AND finish on both (effective
        // opacity walks the parent chain; a fade to 0 mid-pause
        // blocks the fire).
        function dwellEffectiveOpacity() {
            var o = 1, it = dwellArea
            while (it) { o *= it.opacity; it = it.parent }
            return o
        }
        function dwellGate() {
            return Theme.dwellControl && dwellArea.dwellArmed
                && dwellArea.enabled && !ShellState.locked
                && dwellArea.dwellEffectiveOpacity() > 0.01
        }
        NumberAnimation { id: dwellAnim; target: dwellArea
            property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
            onFinished: { dwellArea.dwellDone = true
                if (dwellArea.dwellGate())
                    dwellArea.dwellActivated() } }
        function dwellStart(x, y) {
            dwellArea.dwellX = x; dwellArea.dwellY = y
            if (dwellArea.dwellGate() && !dwellArea.dwellDone)
                dwellAnim.restart()
        }
        function dwellCancel() {
            dwellAnim.stop(); dwellArea.dwellProgress = 0
            dwellArea.dwellDone = false
        }
        function dwellSupersede() {
            dwellAnim.stop(); dwellArea.dwellProgress = 0
            dwellArea.dwellDone = true
        }
        // F3: arming / dwell-on / unlock / enable under a resting
        // pointer starts the pause at the current hover point --
        // dwell users are exactly those who cannot make a precise
        // extra move to trigger a position change.
        function dwellStartIfHovered() {
            if (dwellMouse.containsMouse && !dwellArea.dwellDone
                    && !dwellAnim.running)
                dwellArea.dwellStart(dwellMouse.mouseX,
                                     dwellMouse.mouseY)
        }
        onDwellArmedChanged: dwellArmed ? dwellStartIfHovered()
                                        : dwellCancel()
        onEnabledChanged: enabled ? dwellStartIfHovered()
                                  : dwellCancel()
        onOpacityChanged: if (opacity <= 0.01) dwellCancel()
        Connections { target: ShellState
            function onLockedChanged() {
                if (ShellState.locked) dwellArea.dwellCancel()
                else dwellArea.dwellStartIfHovered() } }
        Connections { target: Theme
            function onDwellControlChanged() {
                if (!Theme.dwellControl) dwellArea.dwellCancel()
                else dwellArea.dwellStartIfHovered() } }
        // Right/middle supersede the pause (they are not accepted
        // by the MouseArea, so resting after one cannot dwell-
        // fire the primary action either).
        TapHandler {
            acceptedButtons: Qt.RightButton | Qt.MiddleButton
            onPressedChanged: if (pressed) dwellArea.dwellSupersede() }
        // F4: scrolling during the pause supersedes this entry;
        // the wheel is forwarded so site onWheel (tray scroll)
        // still receives it.
        WheelHandler {
            onWheel: function(event) {
                dwellArea.dwellSupersede()
                dwellArea.wheel(event) } }
        MouseArea {
            id: dwellMouse
            anchors.fill: parent
            hoverEnabled: true
            // batch882 F1: left+right (mac right-click opens
            // the title/status menu); middle stays unaccepted
            // here and dismisses via click-away. Arrow in
            // both definitions (mac menu titles/rows/Stage cells
            // are arrow; the Stage hand was the odd one out).
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            cursorShape: Qt.ArrowCursor
            Accessible.ignored: true
            onPressed: function(mouse) { dwellArea.dwellSupersede()
                                         dwellArea.pressed(mouse) }
            onReleased: function(mouse) { dwellArea.released(mouse) }
            onClicked: function(mouse) { dwellArea.clicked(mouse) }
            onEntered: { dwellArea.dwellStart(mouseX, mouseY)
                          dwellArea.entered() }
            onExited: { dwellArea.dwellCancel(); dwellArea.exited() }
            onPositionChanged: function(mouse) {
                dwellArea.positionChanged(mouse)
                if (!containsMouse || dwellArea.dwellDone) return
                if (!dwellAnim.running
                        || Math.abs(mouse.x - dwellArea.dwellX) > 8
                        || Math.abs(mouse.y - dwellArea.dwellY) > 8)
                    dwellArea.dwellStart(mouse.x, mouse.y) } }
        // F7: RT/IC solidify the bar (full-alpha, 3px) like every
        // other surface; narrow (<=16px) targets get a centred
        // min-track instead of the old zero-width bar.
        Rectangle { Accessible.ignored: true
            readonly property bool dwellSolid:
                Theme.reduceTransparency || Theme.increaseContrast
            readonly property real dwellTrack:
                parent.width > 16 ? parent.width - 12
                                  : Math.max(4, parent.width - 2)
            height: dwellSolid ? 3 : 2; radius: height / 2
            color: dwellSolid
                ? Qt.rgba(dwellArea.dwellBarColor.r, dwellArea.dwellBarColor.g, dwellArea.dwellBarColor.b, 1)
                : dwellArea.dwellBarColor
            anchors.left: parent.left
            anchors.leftMargin: (parent.width - dwellTrack) / 2
            anchors.bottom: parent.bottom; anchors.bottomMargin: 1
            width: Math.max(2, dwellTrack * dwellArea.dwellProgress)
            visible: dwellArea.dwellProgress > 0
                     && !dwellArea.dwellDone }
    }
    Shortcut { sequence: "Escape"; enabled: win.openMenu !== ""
               onActivated: if (win.submenu.length > 0) {
                                win.submenu = []; win.submenuFor = ""; win.submenuForIndex = -1
                                win.subHighlight = -1
                            } else win.closeAll() }
    Shortcut { sequence: "Down"; enabled: win.openMenu !== ""
               onActivated: win.moveHighlight(1) }
    Shortcut { sequence: "Up"; enabled: win.openMenu !== ""
               onActivated: win.moveHighlight(-1) }
    // Left/Right with no submenu to open/close track across the
    // titles (mac menu keyboard grammar); previously they were dead
    // keys unless the highlighted row happened to have a submenu.
    function trackTitle(dir) {
        var i = -1
        for (var k = 0; k < win.titles.length; ++k)
            if (win.titles[k].id === win.openMenu) i = k
        // Focus/DisplayModes are not titles: Left/Right/Tab
        // enter the title row at its near end instead of dying.
        if (i < 0) i = dir > 0 ? -1 : 0
        for (var step = 0; step < win.titles.length; ++step) {
            i = (i + dir + win.titles.length) % win.titles.length
            if (win.itemsFor(win.titles[i].id).length > 0) break
        }
        win.openMenu = win.titles[i].id
        var title = win.titleItemFor(win.titles[i].id)
        if (title) { var ax = title.mapToItem(null, 0, 0).x
                     win.menuX = ax
                     win.titlePillX = ax
                     win.titlePillW = title.width
                     win.titlePillShown = true }
        var items = win.shownItems
        var cur = items[win.highlight]
        if (!cur || cur.sep || cur.enabled === false)
            win.highlight = -1
        win.typeBuffer = ""
    }
    Shortcut { sequence: "Right"; enabled: win.openMenu !== ""
               onActivated: {
                   var it = win.shownItems[win.highlight]
                   if (win.submenu.length === 0 && it && it.submenu
                           && it.enabled !== false)
                       win.openSubmenu(it, win.highlight)
                   else win.trackTitle(win.rtl ? -1 : 1)
               } }
    Shortcut { sequence: "Left"; enabled: win.openMenu !== ""
               onActivated: if (win.submenu.length > 0) {
                                win.submenu = []; win.submenuFor = ""; win.submenuForIndex = -1
                                win.subHighlight = -1
                            } else win.trackTitle(win.rtl ? 1 : -1) }
    function activateHighlight() {
        if (win.submenu.length > 0 && win.subHighlight >= 0) {
            var sub = win.submenu[win.subHighlight]
            if (sub && sub.enabled !== false && sub.action)
                win.run(sub.action, sub.dbusId)
            return
        }
        var it = win.shownItems[win.highlight]
        if (it && it.submenu && it.enabled !== false)
            win.openSubmenu(it, win.highlight)
        else if (it && it.enabled !== false && it.action)
            win.run(it.action, it.dbusId)
    }
    Shortcut { sequence: "Return"; enabled: win.openMenu !== ""
               onActivated: win.activateHighlight() }
    // Keypad Enter is the same key to a menu (Launcher grammar).
    Shortcut { sequence: "Enter"; enabled: win.openMenu !== ""
               onActivated: win.activateHighlight() }
    Shortcut { sequence: "Home"; enabled: win.openMenu !== ""
               onActivated: win.jumpHighlight(false) }
    Shortcut { sequence: "End"; enabled: win.openMenu !== ""
               onActivated: win.jumpHighlight(true) }
    Shortcut { sequence: "Space"; enabled: win.openMenu !== ""
               onActivated: win.activateHighlight() }
    Shortcut { sequence: "Tab"; enabled: win.openMenu !== ""
               onActivated: win.trackTitle(win.rtl ? -1 : 1) }
    Shortcut { sequence: "Shift+Tab"; enabled: win.openMenu !== ""
               onActivated: win.trackTitle(win.rtl ? 1 : -1) }
    Shortcut { sequence: "PgDown"; enabled: win.openMenu !== ""
               onActivated: win.pageHighlight(1) }
    Shortcut { sequence: "PgUp"; enabled: win.openMenu !== ""
               onActivated: win.pageHighlight(-1) }
    Shortcut { sequence: "Backspace"; enabled: win.openMenu !== ""
               onActivated: win.typeBackspace() }
    // Type-ahead keys: only while a menu is open and this surface
    // holds keyboard focus, so idle typing stays with the app.
    Shortcut { sequence: "a"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("a") }
    Shortcut { sequence: "b"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("b") }
    Shortcut { sequence: "c"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("c") }
    Shortcut { sequence: "d"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("d") }
    Shortcut { sequence: "e"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("e") }
    Shortcut { sequence: "f"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("f") }
    Shortcut { sequence: "g"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("g") }
    Shortcut { sequence: "h"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("h") }
    Shortcut { sequence: "i"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("i") }
    Shortcut { sequence: "j"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("j") }
    Shortcut { sequence: "k"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("k") }
    Shortcut { sequence: "l"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("l") }
    Shortcut { sequence: "m"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("m") }
    Shortcut { sequence: "n"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("n") }
    Shortcut { sequence: "o"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("o") }
    Shortcut { sequence: "p"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("p") }
    Shortcut { sequence: "q"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("q") }
    Shortcut { sequence: "r"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("r") }
    Shortcut { sequence: "s"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("s") }
    Shortcut { sequence: "t"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("t") }
    Shortcut { sequence: "u"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("u") }
    Shortcut { sequence: "v"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("v") }
    Shortcut { sequence: "w"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("w") }
    Shortcut { sequence: "x"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("x") }
    Shortcut { sequence: "y"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("y") }
    Shortcut { sequence: "z"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("z") }
    Shortcut { sequence: "0"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("0") }
    Shortcut { sequence: "1"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("1") }
    Shortcut { sequence: "2"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("2") }
    Shortcut { sequence: "3"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("3") }
    Shortcut { sequence: "4"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("4") }
    Shortcut { sequence: "5"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("5") }
    Shortcut { sequence: "6"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("6") }
    Shortcut { sequence: "7"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("7") }
    Shortcut { sequence: "8"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("8") }
    Shortcut { sequence: "9"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("9") }
    Shortcut { sequence: "-"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("-") }
    Shortcut { sequence: "."; enabled: win.openMenu !== ""
               onActivated: win.typeAhead(".") }
    Shortcut { sequence: "/"; enabled: win.openMenu !== ""
               onActivated: win.typeAhead("/") }
    Shortcut { sequence: ","; enabled: win.openMenu !== ""
               onActivated: win.typeAhead(",") }
    // While a menu is open the surface holds keyboard focus
    // (main.cpp flips interactivity with openMenu); clicking
    // into an app or a panel takes focus away, and the menu
    // must not linger open over it with no way to Escape it.
    onActiveChanged: {
        if (active) win._menuWasActive = true
        else if (win.openMenu !== "" && win._menuWasActive
                 && Date.now() - win._menuOpenedAtMs > 600)
            win.closeAll() }
    // Locking must not leave a menu open under the lock surface
    // to reappear (still holding keyboard focus) after unlock.
    Connections { target: ShellState
                  function onLockedChanged() {
                      if (ShellState.locked) win.closeAll() }
                  // Another overlay claimed ownership (panel,
                  // desktop/Dock context): close now, regardless
                  // of the 600ms activation grace -- that grace
                  // only covers focus loss to apps, never a
                  // shell surface taking the click.
                  function onCloseOverlayRequested(owner) {
                      if (owner === "menu") win.closeAll() } }

    // Settings > Menu Bar > Automatically hide and show the menu
    // bar (customize/menu-bar-automatically-*): Always (and In
    // Full Screen, which the shell cannot yet distinguish from a
    // normal window -- Settings says so) slides the bar up out of
    // its 28px zone; the 4px top strip / hovering the bar reveals
    // it, leaving re-hides after a beat. Never = always shown.
    // An open menu always keeps the bar revealed.
    property string autoHideMode: "Never"
    property bool barRevealed: false
    readonly property bool barShown: win.autoHideMode === "Never"
        || win.barRevealed || win.openMenu !== ""
    Timer { id: barHideTimer; interval: Theme.autoHideGraceMs
            onTriggered: if (!barHover.hovered) win.barRevealed = false }
    MouseArea { anchors.left: parent.left; anchors.right: parent.right
                anchors.top: parent.top; height: 4; z: 10
                hoverEnabled: true; acceptedButtons: Qt.NoButton
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Show menu bar")
                Accessible.onPressAction: if (!ShellState.locked)
                    win.barRevealed = true
                onEntered: { win.barRevealed = true; barHideTimer.stop() } }
    Item { id: barContent; width: win.width; height: 28
           LayoutMirroring.enabled: win.rtl
           LayoutMirroring.childrenInherit: true
           Accessible.ignored: !win.barShown || ShellState.locked
           enabled: win.barShown && !ShellState.locked
           opacity: win.barShown ? 1 : 0
           transform: Translate {
               y: win.barShown ? 0 : -28
               Behavior on y { enabled: !Theme.reduceMotion
                   SpringAnimation { spring: Theme.springPanel
                   damping: Theme.springDamping; epsilon: 0.1 } } }
           Behavior on opacity { NumberAnimation {
               duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
           HoverHandler { id: barHover
               onHoveredChanged: {
                   if (hovered) { win.barRevealed = true
                                  barHideTimer.stop() }
                   else if (win.openMenu === "") barHideTimer.restart()
               } }
    // Soft scrim (not a strip): white ink needs a darkening
    // falloff over pale wallpaper tops. It must fade to zero
    // INSIDE the 28px bar: the old 44px gradient was clipped
    // by the 28px surface at alpha ~0.24 (light) / 0.07
    // (dark), leaving a hard strip edge at y=28 (Dec 20
    // same-wallpaper audit, mean diff 47 light / 15 dark).
    Rectangle { anchors.left: parent.left; anchors.right: parent.right
                anchors.top: parent.top; height: 28
                visible: !win.solidBar
                gradient: Gradient {
                    GradientStop { position: 0.0
                        color: Qt.rgba(0, 0, 0,
                                       Theme.light ? 0.06 : 0.03) }
                    GradientStop { position: 0.65
                        color: Qt.rgba(0, 0, 0,
                                       Theme.light ? 0.02 : 0.01) }
                    GradientStop { position: 1.0
                        color: "transparent" } } }
    Rectangle { anchors.left: parent.left; anchors.right: parent.right
                anchors.top: parent.top; height: 28
                color: win.solidBar || win.showBackground
                       ? Theme.menuBarGlass : "transparent"
        // Liquid Glass bar material: light falloff from the top
        // edge, specular rim along the very top, hairline below.
        // Flat under Reduce Transparency / no-background mode.
        Rectangle { anchors.fill: parent
                    visible: win.solidBar
                    gradient: Gradient {
                        GradientStop { position: 0.0
                            color: Theme.glassSheenTop }
                        GradientStop { position: 0.55
                            color: "transparent" }
                        GradientStop { position: 1.0
                            color: Theme.glassShadeBottom }
                    } }
        // No top rim, no bottom hairline: bar is fully
        // transparent in Clear mode (screenshot study).
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1
                    visible: win.solidBar
                    color: Theme.hairline } }
    // Click-away covers the whole (grown) surface, not just the
    // 28px barContent wrapper. BOTH buttons: right-click inside
    // the grown strip but outside the dropdown used to hit no
    // handler at all (LeftButton-only default) and Wayland does
    // not redeliver to the desktop below -- a dead zone that
    // left the menu up while the user right-clicked again
    // (Dec 23 crash report). Right-click dismisses like macOS.
    MouseArea { width: win.width; height: win.height
                visible: win.openMenu !== ""
                acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                onClicked: win.closeAll() }
    // Tracking pill sits behind the open/hovered title. It SNAPS:
    // the old spring glide (x+width) lagged the pointer by up to
    // 220px at VM frame rates, a black capsule trailing behind
    // the hover (Pratik Dec 20). macOS title highlight is instant.
    Rectangle { id: titlePill; y: 3; height: 22; radius: 11
        x: win.titlePillX; width: win.titlePillW
        color: win.barHover
        opacity: win.titlePillShown ? 1 : 0
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.hoverMs } } }
    Row { id: titleRow; anchors.left: parent.left; anchors.leftMargin: 12
          anchors.top: parent.top; height: 28; spacing: 2; clip: true
          width: Math.max(0, win.width - statusRow.width - 32)
        // No traffic lights here: those belong to windows only.
        Repeater { model: win.titles
            Rectangle { id: title; required property var modelData
                width: Math.min(titleText.implicitWidth + 16,
                                Math.max(64, win.width * 0.18))
                height: 22; radius: 11; clip: true
                anchors.verticalCenter: parent.verticalCenter
                color: win.openMenu === title.modelData.id
                       && !win.titlePillShown
                       ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                // batch866: menu titles/labels/shortcuts are
                // the focused app's dbusmenu text verbatim
                // (cleanLabel strips only "_"), tray/full-name/
                // dictation text likewise external -- PlainText
                // on every sink, never AutoText markup that
                // would fetch an <img> URL with no click.
                Text { textFormat: Text.PlainText; id: titleText; anchors.centerIn: parent
                       width: parent.width - 12
                       horizontalAlignment: Text.AlignHCenter
                       elide: Text.ElideRight
                       text: title.modelData.label
                       style: win.barTextStyle; styleColor: win.barHalo
                       color: win.barInk; font.family: Theme.font; font.pixelSize: Theme.fontSize
                       // Bold is the app menu only (mac grammar),
                       // even when a published menu shares its name.
                       font.bold: title.modelData.id === "__app__" }
                HoverHandler { id: titleHover
                    onHoveredChanged: {
                        if (hovered) {
                            win.titlePillX = title.mapToItem(null, 0, 0).x
                            win.titlePillW = title.width
                            win.titlePillShown = true
                        } else if (win.openMenu === "")
                            win.titlePillShown = false } }
                Accessible.role: Accessible.Button
                Accessible.name: (title.modelData.label || qsTr("App"))
                                 + " menu"
                Accessible.description: win.openMenu
                    === title.modelData.id ? qsTr("Expanded")
                                           : qsTr("Collapsed")
                Accessible.onPressAction: win.toggleTitle(
                    title.modelData.id, title.x, titleHover.hovered,
                    title.width)
                DwellArea { anchors.fill: parent
                    // Armed only to open: while any menu is open,
                    // hover tracking has already switched it to
                    // this title, so a rest here must not close it.
                    dwellArmed: win.openMenu !== title.modelData.id
                    onEntered: if (win.openMenu !== "" && win.openMenu !== title.modelData.id) {
                                   win.openMenu = title.modelData.id
                                   win.menuX = title.mapToItem(null, 0, 0).x
                                   win.titlePillX = title.mapToItem(null, 0, 0).x
                                   win.titlePillW = title.width
                                   win.titlePillShown = true
                                   win.highlight = -1 }
                    onDwellActivated: win.toggleTitle(
                        title.modelData.id, title.x,
                        titleHover.hovered, title.width)
                    onPressed: function(mouse) { win.pressTitle(
                        title.modelData.id, title.x,
                        titleHover.hovered, title.width) }
                    onPositionChanged: function(mouse) {
                        win.dragTitle(title, mouse) }
                    onReleased: function(mouse) {
                        win.releaseTitle(title, mouse) }
                    onClicked: { if (win._suppressTitleClick) {
                                     win._suppressTitleClick = false
                                     return }
                                 win.toggleTitle(
                        title.modelData.id, title.x,
                        titleHover.hovered, title.width) } }
            } }
    }
        Row { id: statusRow; anchors.right: parent.right; anchors.rightMargin: 8; anchors.top: parent.top; height: 28; spacing: 8
            // Tray menu extras (StatusNotifier host): foreign apps'
            // tray icons live in the bar like macOS menu extras.
            Repeater { model: TrayHost.items
                Rectangle { required property var modelData
                            required property int index
                    visible: index < win.maxTrayItems
                    width: 24; height: 22; radius: 11
                    anchors.verticalCenter: parent.verticalCenter
                    color: trayHover.hovered ? win.barHover : "transparent"
                    GlassUI.GlassIcon { anchors.centerIn: parent
                        name: modelData.icon || "app-window"
                        width: 15; height: 15; color: win.barInk }
                    HoverHandler { id: trayHover }
                    // Provenance on hover (batch 10): tooltip is
                    // built by TrayHost from the authenticated
                    // owner (exe/service), never the item's
                    // self-claimed title alone -- a tray extra
                    // beside the system indicators is attributable.
                    GlassUI.GlassTooltip {
                        text: modelData.tooltip || modelData.appName
                              || modelData.title || modelData.id || ""
                        shown: trayHover.hovered; above: false
                        onTipVisibleChanged:
                            win.trayTipShown = tipVisible }
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.tooltip
                        || modelData.appName || modelData.title
                        || modelData.id || "Tray item"
                    Accessible.onPressAction: TrayHost.activate(
                        modelData.service, modelData.path, 0, 28)
                    DwellArea { anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onDwellActivated: TrayHost.activate(
                            modelData.service, modelData.path, 0, 28)
                        onClicked: function(mouse) {
                            if (mouse.button === Qt.RightButton)
                                TrayHost.secondaryActivate(
                                    modelData.service, modelData.path, 0, 28)
                            else TrayHost.activate(
                                modelData.service, modelData.path, 0, 28) }
                        onWheel: function(wheel) {
                            TrayHost.scroll(modelData.service,
                                modelData.path,
                                wheel.angleDelta.y > 0 ? 1 : -1,
                                "vertical") } } } }
            Rectangle { width: vpnText.implicitWidth + 31; height: 20; radius: 10
                anchors.verticalCenter: parent.verticalCenter
                visible: win.showVpn && System.vpnActive
                color: Theme.card; border.color: Theme.hairline; border.width: 1
                Row { anchors.centerIn: parent; spacing: 4
                    GlassUI.GlassIcon { name: "vpn"; width: 13; height: 13
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.text }
                    Text { textFormat: Text.PlainText; id: vpnText
                    text: "VPN"; color: Theme.text
                    font.family: Theme.font; font.pixelSize: Theme.caption
                    font.weight: Font.DemiBold } }
                Accessible.role: Accessible.StaticText
                Accessible.name: qsTr("VPN connected: %1").arg(System.vpnName)
                DwellArea { anchors.fill: parent; anchors.margins: -4
                            onDwellActivated:
                                ShellState.toggleControlCentre()
                            onClicked: ShellState.toggleControlCentre() } }
            Rectangle { width: 28; height: 22; radius: 11
                anchors.verticalCenter: parent.verticalCenter
                visible: Notifications.focusMode && win.showFocus
                color: ShellState.notificationsOpen
                       || hoverFocus.hovered
                       ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                GlassUI.GlassIcon { anchors.centerIn: parent; name: "focus"
                       width: Theme.sidebarIconSize; height: Theme.sidebarIconSize; color: win.barInk; haloColor: win.barHalo }
                HoverHandler { id: hoverFocus }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Focus, %1")
                    .arg(Notifications.focusModeName)
                Accessible.onPressAction: win.toggleFocusMenu(parent)
                DwellArea { anchors.fill: parent
                    onDwellActivated: win.toggleFocusMenu(parent)
                    onClicked: win.toggleFocusMenu(parent) } }
            GlassUI.GlassIcon { name: System.wifiOn ? "wifi" : "wifi-off"; width: Theme.sidebarIconSize; height: Theme.sidebarIconSize
                anchors.verticalCenter: parent.verticalCenter
                color: System.wifiOn ? win.barInk : win.barInkDim; haloColor: win.barHalo
                visible: System.wifiAvailable && win.showWifi
                Accessible.role: Accessible.Button
                Accessible.name: System.wifiOn
                    ? qsTr("Wi-Fi on. Wi-Fi settings")
                    : qsTr("Wi-Fi off. Wi-Fi settings")
                Accessible.onPressAction:
                    ShellState.openControlCentre("wifi")
                DwellArea { anchors.fill: parent; anchors.margins: -6
                            onDwellActivated:
                                ShellState.openControlCentre("wifi")
                            onClicked: ShellState.openControlCentre("wifi") } }
            GlassUI.GlassIcon { name: "bluetooth"; width: Theme.sidebarIconSize - 1; height: Theme.sidebarIconSize - 1
                anchors.verticalCenter: parent.verticalCenter
                color: System.bluetoothOn ? win.barInk : win.barInkDim; haloColor: win.barHalo
                visible: System.bluetoothAvailable && win.showBluetooth
                Accessible.role: Accessible.Button
                Accessible.name: System.bluetoothOn
                    ? qsTr("Bluetooth on. Control Centre")
                    : qsTr("Bluetooth off. Control Centre")
                Accessible.onPressAction:
                    ShellState.toggleControlCentre()
                DwellArea { anchors.fill: parent; anchors.margins: -6
                            onDwellActivated:
                                ShellState.toggleControlCentre()
                            onClicked: ShellState.toggleControlCentre() } }
            GlassUI.GlassIcon { name: System.volumeMuted ? "sound-mute" : "sound"
                width: Theme.sidebarIconSize; height: Theme.sidebarIconSize; anchors.verticalCenter: parent.verticalCenter
                color: win.barInk; haloColor: win.barHalo; visible: System.volume >= 0 && win.showSound
                Accessible.role: Accessible.Button
                Accessible.name: System.volumeMuted
                    ? qsTr("Sound muted. Control Centre")
                    : qsTr("Sound, %1 percent. Control Centre")
                          .arg(System.volume)
                Accessible.onPressAction:
                    ShellState.toggleControlCentre()
                DwellArea { anchors.fill: parent; anchors.margins: -6
                            onDwellActivated:
                                ShellState.toggleControlCentre()
                            onClicked: ShellState.toggleControlCentre() } }
            Rectangle { width: battWarnText.implicitWidth + 16
                height: 20; radius: 10
                anchors.verticalCenter: parent.verticalCenter
                visible: win.chargingNotify
                         && System.battery >= 0
                         && System.battery <= 20
                         && !win.batteryWarnDismissed
                color: Theme.card
                border.color: Theme.danger; border.width: 1
                Text { textFormat: Text.PlainText; id: battWarnText; anchors.centerIn: parent
                    text: qsTr("Battery low · %1%").arg(
                        System.battery)
                    color: Theme.danger; font.family: Theme.font
                    font.pixelSize: Theme.caption
                    font.weight: Font.DemiBold }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr(
                    "Battery low, %1 percent. Dismiss warning.")
                    .arg(System.battery)
                Accessible.onPressAction:
                    win.batteryWarnDismissed = true
                DwellArea { anchors.fill: parent
                            anchors.margins: -4
                            onDwellActivated:
                                win.batteryWarnDismissed = true
                            onClicked:
                                win.batteryWarnDismissed = true } }
            Rectangle { width: battRow.implicitWidth + 12; height: 22; radius: 11
                anchors.verticalCenter: parent.verticalCenter
                visible: System.battery >= 0 && win.showBattery
                color: hoverBattery.hovered ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                Row { id: battRow; anchors.centerIn: parent; spacing: 4
                    GlassUI.GlassIcon { name: "battery"; width: 20; height: 16
                        level: System.battery
                        anchors.verticalCenter: parent.verticalCenter
                        color: System.battery <= 20 ? Theme.danger
                                                     : win.barInk }
                    Text { textFormat: Text.PlainText; text: System.battery + "%"
                           visible: win.showBatteryPct
                           anchors.verticalCenter: parent.verticalCenter
                           style: win.barTextStyle; styleColor: win.barHalo
                           color: win.barInk; font.family: Theme.font
                           font.pixelSize: Theme.fontSize } }
                HoverHandler { id: hoverBattery }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr(
                    "Battery, %1 percent. Control Centre")
                    .arg(System.battery)
                Accessible.onPressAction:
                    ShellState.toggleControlCentre()
                DwellArea { anchors.fill: parent
                            onDwellActivated:
                                ShellState.toggleControlCentre()
                            onClicked: ShellState.toggleControlCentre() } }
            Rectangle { width: dictRow.implicitWidth + 12; height: 22
                radius: 11; anchors.verticalCenter: parent.verticalCenter
                visible: win.showDictation
                color: System.dictationState === "recording"
                    ? Theme.danger
                    : hoverDictation.hovered ? win.barHover
                                             : "transparent"
                Behavior on color { ColorAnimation {
                    duration: Theme.hoverMs } }
                Row { id: dictRow; anchors.centerIn: parent; spacing: 4
                    GlassUI.GlassIcon { name: "mic"
                        width: Theme.sidebarIconSize
                        height: Theme.sidebarIconSize
                        anchors.verticalCenter: parent.verticalCenter
                        color: System.dictationState === "recording"
                            ? Theme.accentInk : win.barInk }
                    Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                        visible: System.dictationState !== "idle"
                        text: System.dictationStatus
                        style: win.barTextStyle; styleColor: win.barHalo
                        color: System.dictationState === "recording"
                            ? Theme.accentInk : win.barInkDim
                        font.family: Theme.font
                        font.pixelSize: Theme.caption } }
                HoverHandler { id: hoverDictation }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Dictation: %1")
                    .arg(System.dictationStatus.length > 0
                         ? System.dictationStatus : qsTr("ready"))
                Accessible.onPressAction: System.dictationToggle()
                DwellArea { anchors.fill: parent
                    onDwellActivated: System.dictationToggle()
                    onClicked: System.dictationToggle() } }
            Rectangle { width: 28; height: 22; radius: 11; anchors.verticalCenter: parent.verticalCenter
                visible: win.showSearch
                color: ShellState.searchOpen || hoverSearch.hovered
                       ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                GlassUI.GlassIcon { anchors.centerIn: parent; name: "search"
                       width: Theme.sidebarIconSize; height: Theme.sidebarIconSize; color: win.barInk; haloColor: win.barHalo }
                HoverHandler { id: hoverSearch }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Search")
                Accessible.checkable: true
                Accessible.checked: ShellState.searchOpen
                Accessible.onPressAction: ShellState.toggleSearch()
                DwellArea { anchors.fill: parent
                    onDwellActivated: ShellState.toggleSearch()
                    onClicked: ShellState.toggleSearch() } }
            Rectangle { width: 28; height: 22; radius: 11; anchors.verticalCenter: parent.verticalCenter
                color: ShellState.controlCentreOpen
                       || hoverControlCentre.hovered
                       ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                // Control Centre glyph (video): two stacked
                // toggle switches, knobs opposite -- not sliders.
                Item { anchors.centerIn: parent; width: 17; height: 13
                    Rectangle { width: 17; height: 6; radius: 3
                        color: "transparent"
                        border.color: win.barInk; border.width: 1.1
                        Rectangle { width: 4; height: 4; radius: 2
                            color: win.barInk
                            anchors.right: parent.right
                            anchors.rightMargin: 0.7
                            anchors.verticalCenter: parent.verticalCenter } }
                    Rectangle { width: 17; height: 6; radius: 3; y: 7
                        color: "transparent"
                        border.color: win.barInk; border.width: 1.1
                        Rectangle { width: 4; height: 4; radius: 2
                            color: win.barInk
                            anchors.left: parent.left
                            anchors.leftMargin: 0.7
                            anchors.verticalCenter: parent.verticalCenter } } }
                HoverHandler { id: hoverControlCentre }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Control Centre")
                Accessible.checkable: true
                Accessible.checked: ShellState.controlCentreOpen
                Accessible.onPressAction: ShellState.toggleControlCentre()
                DwellArea { anchors.fill: parent
                    onDwellActivated: ShellState.toggleControlCentre()
                    onClicked: ShellState.toggleControlCentre() } }
            Rectangle { width: 28; height: 22; radius: 11; anchors.verticalCenter: parent.verticalCenter
                visible: win.showWidgets
                color: ShellState.widgetsOpen || hoverWidgets.hovered
                       ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                GlassUI.GlassIcon { anchors.centerIn: parent; name: "widgets"
                       width: Theme.sidebarIconSize; height: Theme.sidebarIconSize; color: win.barInk; haloColor: win.barHalo }
                HoverHandler { id: hoverWidgets }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Widgets")
                Accessible.checkable: true
                Accessible.checked: ShellState.widgetsOpen
                Accessible.onPressAction: ShellState.toggleWidgets()
                DwellArea { anchors.fill: parent
                    onDwellActivated: ShellState.toggleWidgets()
                    onClicked: ShellState.toggleWidgets() } }
            Rectangle { id: displayIcon; width: 28; height: 22; radius: 11; anchors.verticalCenter: parent.verticalCenter
                visible: win.showDisplay
                color: hoverDisplay.hovered ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
GlassUI.GlassIcon { anchors.centerIn: parent; name: "display"
                       width: Theme.sidebarIconSize; height: Theme.sidebarIconSize; color: win.barInk; haloColor: win.barHalo }
                HoverHandler { id: hoverDisplay }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Display")
                Accessible.onPressAction:
                    win.toggleDisplayModes(displayIcon)
                DwellArea { anchors.fill: parent
                    // Armed only to open the mode list (or, with
                    // resolution changes off, to act): resting on
                    // the icon must not close its own open menu.
                    dwellArmed: !(win.allowResolution
                                  && win.openMenu === "DisplayModes")
                    onDwellActivated:
                        win.toggleDisplayModes(displayIcon)
                    onClicked: win.toggleDisplayModes(displayIcon) } }
            Rectangle { width: 28; height: 22; radius: 11; anchors.verticalCenter: parent.verticalCenter
                visible: win.showNowPlaying && Mpris.available
                         && Mpris.playbackStatus !== "Stopped"
                color: hoverNowPlaying.hovered ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                GlassUI.GlassIcon { anchors.centerIn: parent; name: "music"
                       width: Theme.sidebarIconSize; height: Theme.sidebarIconSize
                       color: Mpris.playbackStatus === "Playing"
                              ? Theme.accent : win.barInkDim }
                HoverHandler { id: hoverNowPlaying }
                Accessible.role: Accessible.Button
                Accessible.name: Mpris.playbackStatus === "Playing"
                    ? qsTr("Now Playing, playing. Pause")
                    : qsTr("Now Playing, paused. Play")
                Accessible.onPressAction:
                    if (Mpris.canPlayPause) Mpris.playPause()
                    else ShellState.toggleControlCentre()
                DwellArea { anchors.fill: parent
                    onDwellActivated:
                        if (Mpris.canPlayPause) Mpris.playPause()
                        else ShellState.toggleControlCentre()
                    onClicked: if (Mpris.canPlayPause) Mpris.playPause()
                               else ShellState.toggleControlCentre() } }
            Rectangle { width: 28; height: 22; radius: 11; anchors.verticalCenter: parent.verticalCenter
                visible: win.showA11y
                color: ShellState.accessibilityOpen || hoverA11y.hovered ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                GlassUI.GlassIcon { anchors.centerIn: parent; name: "accessibility"
                       width: Theme.sidebarIconSize; height: Theme.sidebarIconSize; color: win.barInk; haloColor: win.barHalo }
                HoverHandler { id: hoverA11y }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Accessibility Shortcuts")
                Accessible.checkable: true
                Accessible.checked: ShellState.accessibilityOpen
                Accessible.onPressAction:
                    ShellState.toggleAccessibility()
                DwellArea { anchors.fill: parent
                    onDwellActivated: ShellState.toggleAccessibility()
                    onClicked: ShellState.toggleAccessibility() } }
            Rectangle { width: 28; height: 22; radius: 11
                anchors.verticalCenter: parent.verticalCenter
                visible: win.showNearby
                color: hoverNearby.hovered ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
GlassUI.GlassIcon { anchors.centerIn: parent; name: "nearby"
                       width: Theme.sidebarIconSize; height: Theme.sidebarIconSize; color: win.barInk; haloColor: win.barHalo }
                HoverHandler { id: hoverNearby }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Nearby. Devices settings")
                Accessible.onPressAction: Apps.launchExec(
                        "glass-settings --pane=Devices")
                DwellArea { anchors.fill: parent
                    onDwellActivated: Apps.launchExec(
                        "glass-settings --pane=Devices")
                    onClicked: Apps.launchExec(
                        "glass-settings --pane=Devices") } }
            Rectangle { width: 28; height: 22; radius: 11
                anchors.verticalCenter: parent.verticalCenter
                visible: win.showStage
                color: hoverStage.hovered ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                GlassUI.GlassIcon { anchors.centerIn: parent; name: "stage"
                       width: Theme.sidebarIconSize; height: Theme.sidebarIconSize; color: win.barInk; haloColor: win.barHalo }
                HoverHandler { id: hoverStage }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Stage Manager. Desktop and Dock settings")
                Accessible.onPressAction: Apps.launchExec(
                        "glass-settings \"--pane=Desktop & Dock\"")
                DwellArea { anchors.fill: parent
                    onDwellActivated: Apps.launchExec(
                        "glass-settings \"--pane=Desktop & Dock\"")
                    onClicked: Apps.launchExec(
                        "glass-settings \"--pane=Desktop & Dock\"") } }
            Rectangle { width: 28; height: 22; radius: 11
                anchors.verticalCenter: parent.verticalCenter
                visible: win.showMirror
                color: hoverMirror.hovered ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                GlassUI.GlassIcon { anchors.centerIn: parent; name: "mirror"
                       width: Theme.sidebarIconSize; height: Theme.sidebarIconSize; color: win.barInk; haloColor: win.barHalo }
                HoverHandler { id: hoverMirror }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Screen Mirroring. Displays settings")
                Accessible.onPressAction: Apps.launchExec(
                        "glass-settings --pane=Displays")
                DwellArea { anchors.fill: parent
                    onDwellActivated: Apps.launchExec(
                        "glass-settings --pane=Displays")
                    onClicked: Apps.launchExec(
                        "glass-settings --pane=Displays") } }
            Rectangle { width: 28; height: 22; radius: 11
                anchors.verticalCenter: parent.verticalCenter
                visible: win.showBackup
                color: hoverBackup.hovered ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                GlassUI.GlassIcon { anchors.centerIn: parent; name: "backup"
                       width: Theme.sidebarIconSize; height: Theme.sidebarIconSize; color: win.barInk; haloColor: win.barHalo }
                HoverHandler { id: hoverBackup }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Backup. General settings")
                Accessible.onPressAction: Apps.launchExec(
                        "glass-settings --pane=General")
                DwellArea { anchors.fill: parent
                    onDwellActivated: Apps.launchExec(
                        "glass-settings --pane=General")
                    onClicked: Apps.launchExec(
                        "glass-settings --pane=General") } }
            Rectangle { width: inputCode.implicitWidth + 14; height: 22; radius: 11
                anchors.verticalCenter: parent.verticalCenter
                visible: win.showInputMenu
                         && win.inputLayoutCode !== ""
                color: hoverInput.hovered ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                Text { textFormat: Text.PlainText; id: inputCode; anchors.centerIn: parent
                       text: win.inputLayoutCode; color: win.barInk
                       style: win.barTextStyle; styleColor: win.barHalo
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize }
                HoverHandler { id: hoverInput }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr(
                    "Input source, %1. Keyboard settings")
                    .arg(win.inputLayoutCode)
                Accessible.onPressAction: Apps.launchExec(
                    "glass-settings --pane=Keyboard")
                DwellArea { anchors.fill: parent
                    onDwellActivated: Apps.launchExec(
                        "glass-settings --pane=Keyboard")
                    onClicked: Apps.launchExec(
                        "glass-settings --pane=Keyboard") } }
            Rectangle { width: fastUserRow.implicitWidth + 12; height: 22; radius: 11
                anchors.verticalCenter: parent.verticalCenter
                visible: win.fastUserShown
                color: hoverFastUser.hovered ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                Row { id: fastUserRow; anchors.centerIn: parent; spacing: 5
                    GlassUI.GlassIcon { name: "user"; width: 15; height: 15
                        anchors.verticalCenter: parent.verticalCenter
                        visible: win.fastUserStyle === "Icon"
                        color: win.barInk }
                    Text { textFormat: Text.PlainText; text: win.fastUserStyle === "Full name"
                                 && ShellPrefs.userFullName() !== ""
                                 ? ShellPrefs.userFullName()
                                 : System.userName
                           visible: win.fastUserStyle !== "Icon"
                           anchors.verticalCenter: parent.verticalCenter
                           style: win.barTextStyle; styleColor: win.barHalo
                           color: win.barInk; font.family: Theme.font
                           font.pixelSize: Theme.fontSize } }
                HoverHandler { id: hoverFastUser }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("%1. Vision menu").arg(
                    ShellPrefs.userFullName() !== ""
                    ? ShellPrefs.userFullName() : System.userName)
                Accessible.onPressAction: win.toggleVisionMenu()
                DwellArea { anchors.fill: parent
                    // User menu = the Vision menu (lock, sleep,
                    // restart, shut down), anchored at the right.
                    // Armed only to open, like the titles.
                    dwellArmed: win.openMenu !== "Vision"
                    onDwellActivated: win.toggleVisionMenu()
                    onClicked: win.toggleVisionMenu() } }
            // Timer/stopwatch item (Clock's clock/menuBar*
            // publish): icon + ticking text, finished in accent;
            // click opens Clock. Hidden when nothing is running.
            Rectangle { width: clockItemRow.implicitWidth + 12
                        height: 22; radius: 11
                anchors.verticalCenter: parent.verticalCenter
                visible: win.clockItemVisible
                color: hoverClockItem.hovered ? win.barHover
                                              : "transparent"
                Behavior on color {
                    ColorAnimation { duration: Theme.hoverMs } }
                HoverHandler { id: hoverClockItem }
                Accessible.role: Accessible.Button
                Accessible.name: win.clockItemAccessibleName()
                Accessible.onPressAction:
                    Apps.launchExec("glass-clock")
                DwellArea { anchors.fill: parent
                    onDwellActivated:
                        Apps.launchExec("glass-clock")
                    onClicked: Apps.launchExec("glass-clock") }
                Row { id: clockItemRow; spacing: 5
                      anchors.centerIn: parent
                    GlassUI.GlassIcon {
                        name: win.clockItemKind === "stopwatch"
                              ? "clock" : "hourglass"
                        width: 15; height: 15
                        anchors.verticalCenter:
                            parent.verticalCenter
                        color: win.clockItemFinished
                               ? Theme.accent : win.barInk }
                    Text { textFormat: Text.PlainText; text: win.clockItemText
                           color: win.clockItemFinished
                                  ? Theme.accent : win.barInk
                           style: win.barTextStyle
                           styleColor: win.barHalo
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           font.bold: win.clockItemFinished
                           anchors.verticalCenter:
                               parent.verticalCenter }
                    // Laps, secondary to the elapsed time
                    // (muted caption, mac grammar): count,
                    // last lap, current lap ticking locally.
                    // No pill/background of its own — the bar
                    // stays transparent, text on wallpaper.
                    Text { textFormat: Text.PlainText; text: win.clockItemLapText
                           visible: win.clockItemLapsShown
                           color: win.barInkDim
                           style: win.barTextStyle
                           styleColor: win.barHalo
                           font.family: Theme.font
                           font.pixelSize: Theme.caption
                           anchors.verticalCenter:
                               parent.verticalCenter }
                    Text { textFormat: Text.PlainText; text: win.clockItemLabel
                           visible: win.clockItemLabel !== ""
                           color: win.barInkDim
                           style: win.barTextStyle
                           styleColor: win.barHalo
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           width: 90
                           elide: Text.ElideRight
                           anchors.verticalCenter:
                               parent.verticalCenter } } }
            // Clock click opens Notification Centre (macOS-first). The
            // badge counts centre items; referencing Notifications here
            // also instantiates the singleton (and its D-Bus server)
            // at shell startup.
            Rectangle { width: clockRow.implicitWidth + 12; height: 22; radius: 11
                anchors.verticalCenter: parent.verticalCenter
                color: ShellState.notificationsOpen
                       || hoverClock.hovered
                       ? win.barHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                HoverHandler { id: hoverClock }
                Accessible.role: Accessible.Button
                Accessible.name: clock.text
                    + qsTr(". Notification Centre")
                Accessible.checkable: true
                Accessible.checked: ShellState.notificationsOpen
                Accessible.onPressAction:
                    ShellState.toggleNotifications()
                DwellArea { anchors.fill: parent
                            onDwellActivated:
                                ShellState.toggleNotifications()
                            onClicked: ShellState.toggleNotifications() }
            Row { id: clockRow; spacing: 5; anchors.centerIn: parent
                Loader { id: analogueLoader; width: 18; height: 18
                       active: win.clockStyle === "Analogue"
                       anchors.verticalCenter: parent.verticalCenter
                       sourceComponent: Canvas { width: 18; height: 18
                       onPaint: {
                           var ctx = getContext("2d"); ctx.reset()
                           var cx = 9, cy = 9, n = new Date()
                           ctx.strokeStyle = win.barInk; ctx.lineWidth = 1.4
                           ctx.beginPath(); ctx.arc(cx, cy, 8, 0, 6.2832)
                           ctx.stroke()
                           var ha = ((n.getHours() % 12)
                                     + n.getMinutes() / 60) * 0.5236
                               - 1.5708
                           var ma = (n.getMinutes()
                                     + n.getSeconds() / 60) * 0.1047
                               - 1.5708
                           ctx.lineWidth = 1.8; ctx.beginPath()
                           ctx.moveTo(cx, cy)
                           ctx.lineTo(cx + Math.cos(ha) * 4.5,
                                      cy + Math.sin(ha) * 4.5); ctx.stroke()
                           ctx.lineWidth = 1.2; ctx.beginPath()
                           ctx.moveTo(cx, cy)
                           ctx.lineTo(cx + Math.cos(ma) * 6.5,
                                      cy + Math.sin(ma) * 6.5); ctx.stroke()
                       } } }
                Text { textFormat: Text.PlainText; id: clock; color: win.barInk; font.family: Theme.font; font.pixelSize: Theme.fontSize
                       style: win.barTextStyle; styleColor: win.barHalo
                       font.bold: win.clockStyle === "Bold"
                       anchors.verticalCenter: parent.verticalCenter
                       function tick() {
                           var sep = win.clockFlash && !win.colonOn
                                     ? " " : ":"
                           var timeFmt = (win.clock24h ? "HH" : "h")
                               + "'" + sep + "'mm"
                               + (win.clockSeconds
                                  ? "'" + sep + "'ss" : "")
                               + (win.clock24h ? "" : " AP")
                           var fmt = (win.clockDay ? "ddd " : "")
                               + (win.clockDate
                                  ? win.clockDateFormat + " " : "")
                               + timeFmt
                           text = Qt.formatDateTime(new Date(), fmt)
                           if (analogueLoader.item)
                               analogueLoader.item.requestPaint() }
                       Component.onCompleted: tick()
                       // Wake on the minute boundary (+50ms slack):
                       // a flat 10s poll showed the old minute for
                       // up to 10s after it rolled over.
                       Timer { id: clockTimer; running: true; repeat: true
                               interval: (win.clockSeconds
                                          || win.clockFlash) ? 1000
                                   : 60050 - (Date.now() % 60000)
                               onTriggered: {
                                   win.colonOn = !win.colonOn
                                   clock.tick()
                                   win.tickClockItem()
                                   // Re-phase every fire: a fixed
                                   // interval drifts off the boundary.
                                   // A running timer/stopwatch keeps
                                   // the 1 s tick until it stops.
                                   if (!win.clockSeconds && !win.clockFlash
                                           && !(win.clockItemVisible
                                                && win.clockItemRunning))
                                       clockTimer.interval =
                                           60050 - (Date.now() % 60000)
                                   else
                                       clockTimer.interval = 1000 } }
                       } } }
        }
    } // barContent
    GlassPanel { id: menuPanel
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true
        backdropSurface: "menubar"; backdropAnchor: "full"
        visible: win.openMenu !== "" || opacity > 0.01
        x: Math.max(6, Math.min(win.menuX, win.width - width - 6)); y: 32
        width: 288
        // Cap by SCREEN, not win.height: win.height derives
        // from this panel, so the old cap was circular and
        // menus settled at ~120px with a scroll chevron.
        height: Math.min(menuCol.implicitHeight + 12,
                         Math.max(120, Screen.height - 48))
        radius: Theme.radiusMenu
        color: Theme.glass
        opacity: win.openMenu !== "" ? 1 : 0
        scale: win.openMenu !== "" ? 1 : 0.97
        transformOrigin: win.menuX <= x + 1 ? Item.TopLeft
                                            : Item.TopRight
        // x/height SNAP on title switch (no spring glide): the
        // gliding panel + its shadow/backdrop trailed ~190px
        // behind the hover at VM frame rates (black trail,
        // Pratik Dec 20). macOS menus track instantly.
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? 0
                : win.openMenu !== "" ? Theme.popInMs : Theme.popOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation { duration: win.openMenu !== ""
                              ? Theme.popInMs : Theme.popOutMs
                              easing.type: Easing.OutQuint } }
        // Highlight pill: snaps row to row (mac tracking).
        Rectangle { id: menuPill; x: 6; width: menuPanel.width - 12
            height: 28; radius: Theme.radiusChip
            color: Theme.accent
            y: 6 + win.itemY(win.shownItems, win.highlightRow)
               - menuFlick.contentY
            opacity: win.openMenu !== "" && win.highlight >= 0
                     && win.shownItems[win.highlight]
                     && !win.shownItems[win.highlight].sep
                     && win.shownItems[win.highlight].enabled !== false
                     ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.reduceMotion ? 0 : Theme.hoverMs } } }
        Flickable { id: menuFlick; anchors.fill: parent
            anchors.margins: 6; clip: true
            contentHeight: menuCol.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
        Column { id: menuCol; width: menuFlick.width; spacing: 0
            Repeater { model: win.shownItems
                Item { id: menuItem; required property var modelData
                       required property int index
                    width: menuCol.width
                    height: menuItem.modelData.sep ? 9 : 28
                    // Disabled options fade as a whole row
                    // (label/icon/detail/shortcut/chevron/halo);
                    // inert already: no highlight, no click.
                    opacity: menuItem.modelData.enabled === false
                             ? Theme.menuDisabledOpacity : 1
                    // Menu rows for assistive tech (the titles and
                    // status items already are; the rows were
                    // mouse/keyboard only): name + checked/
                    // submenu/detail/disabled state, press runs
                    // the same activate() as click. Separators
                    // stay role-less. No Tab stops -- the bar
                    // takes keyboard only while a menu is open,
                    // and arrows/type-ahead own it then.
                    function activate() {
                        if (menuItem.modelData.sep
                                || ShellState.locked) return
                        if (menuItem.modelData.enabled === false) return
                        if (menuItem.modelData.submenu)
                            win.openSubmenu(menuItem.modelData,
                                            menuItem.index)
                        else if (menuItem.modelData.enabled !== false)
                            win.run(menuItem.modelData.action,
                                    menuItem.modelData.dbusId) }
                    Accessible.role: menuItem.modelData.sep
                                     ? Accessible.NoRole
                                     : Accessible.MenuItem
                    Accessible.name: menuItem.modelData.label || ""
                    Accessible.checkable:
                        menuItem.modelData.checked !== undefined
                    Accessible.checked:
                        menuItem.modelData.checked === true
                    Accessible.description: {
                        var parts = []
                        if (menuItem.modelData.enabled === false)
                            parts.push(qsTr("Unavailable"))
                        if (menuItem.modelData.submenu)
                            parts.push(qsTr("Has submenu"))
                        if (menuItem.modelData.shortcut)
                            parts.push(menuItem.modelData.shortcut)
                        if (menuItem.modelData.detail)
                            parts.push(menuItem.modelData.detail)
                        if (win.highlight === menuItem.index
                                && menuItem.modelData.enabled !== false)
                            parts.push(qsTr("Highlighted"))
                        return parts.join(", ") }
                    Accessible.focusable: true
                    Accessible.focused: win.highlight === menuItem.index
                    Accessible.onPressAction: menuItem.activate()
                    Rectangle { anchors.centerIn: parent; width: parent.width - 16
                        height: 1; color: Theme.hairline
                        visible: menuItem.modelData.sep === true }
                    // Loader-gated: most rows are unchecked, so the
                    // check/chevron icon trees (Image+Loaders each)
                    // are built only on rows that show them.
                    Loader { anchors.left: parent.left; anchors.leftMargin: 7
                           anchors.verticalCenter: parent.verticalCenter
                           active: !menuItem.modelData.sep
                                   && menuItem.modelData.checked === true
                           sourceComponent: GlassUI.GlassIcon {
                               name: "check"; width: 13; height: 13
                               haloColor: win.highlight === menuItem.index
                                      && menuItem.modelData.enabled !== false
                                      ? "transparent" : win.menuHalo
                               color: win.highlight === menuItem.index
                                      && menuItem.modelData.enabled !== false
                                      ? "white" : Theme.text } }
                    Loader { anchors.left: parent.left
                           anchors.leftMargin: 25
                           anchors.verticalCenter: parent.verticalCenter
                           active: !menuItem.modelData.sep
                           sourceComponent: GlassUI.GlassIcon {
                               name: win.glyphFor(menuItem.modelData)
                               width: 15; height: 15
                               haloColor: win.highlight === menuItem.index
                                      && menuItem.modelData.enabled !== false
                                      ? "transparent" : win.menuHalo
                               color: win.highlight === menuItem.index
                                      && menuItem.modelData.enabled !== false
                                      ? "white" : Theme.text } }
                    Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 48
                           anchors.right: parent.right
                           anchors.rightMargin: menuItem.modelData.submenu
                                                ? 30 : 64
                           elide: Text.ElideRight
                           anchors.verticalCenter: parent.verticalCenter
                           visible: !menuItem.modelData.sep
                           text: menuItem.modelData.label || ""
                           color: win.highlight === menuItem.index
                                && menuItem.modelData.enabled !== false
                                ? "white" : Theme.text
                           style: win.highlight === menuItem.index
                                && menuItem.modelData.enabled !== false
                                ? Text.Normal : win.menuTextStyle
                           styleColor: win.menuHalo
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           font.weight: Font.Normal }
                    Loader { anchors.right: parent.right
                           anchors.rightMargin: 10
                           anchors.verticalCenter: parent.verticalCenter
                           active: !!menuItem.modelData.submenu
                           sourceComponent: GlassUI.GlassIcon {
                               name: "chevron-right"; width: 13; height: 13
                               haloColor: win.highlight === menuItem.index
                                      && menuItem.modelData.enabled !== false
                                      ? "transparent" : win.menuHalo
                               color: menuItem.modelData.enabled === false
                                      ? Theme.text
                                      : win.highlight === menuItem.index
                                      ? "white" : win.menuMuted } }
                    Text { textFormat: Text.PlainText; anchors.right: parent.right; anchors.rightMargin: 10
                           anchors.verticalCenter: parent.verticalCenter
                           width: 54; elide: Text.ElideRight
                           horizontalAlignment: Text.AlignRight
                           visible: !menuItem.modelData.sep
                                    && !menuItem.modelData.submenu
                           text: menuItem.modelData.shortcut || menuItem.modelData.detail || ""
                           color: menuItem.modelData.enabled === false
                                  ? Theme.text
                                  : win.highlight === menuItem.index
                                  ? Qt.rgba(1,1,1,0.75) : win.menuMuted
                           style: win.highlight === menuItem.index
                                  && menuItem.modelData.enabled !== false
                                  ? Text.Normal : win.menuTextStyle
                           styleColor: win.menuHalo
                           font.family: Theme.font; font.pixelSize: Theme.subhead
                           font.weight: win.menuMutedWeight }
                    DwellArea { anchors.fill: parent
                        enabled: win.openMenu !== ""
                                 && !menuItem.modelData.sep
                        // Inert when disabled/separator, after the
                        // menu closes, and on a submenu row whose
                        // submenu hover already opened (dwelling
                        // there must not reset its highlight).
                        dwellArmed: win.openMenu !== ""
                            && !menuItem.modelData.sep
                            && menuItem.modelData.enabled !== false
                            && (!menuItem.modelData.submenu
                                || win.submenuForIndex
                                   !== menuItem.index)
                        // White on the accent highlight pill.
                        dwellBarColor: win.highlight === menuItem.index
                                       ? "white" : Theme.focusRing
                        onEntered: { // F5: disabled rows are inert:
                            // highlight + open submenu untouched.
                            if (menuItem.modelData.enabled === false) return
                            win.highlight = menuItem.index
                            if (menuItem.modelData.submenu)
                                win.hoverSubmenu(menuItem.modelData,
                                                 menuItem.index)
                            else win.hoverNoSubmenu() }
                        onDwellActivated: menuItem.activate()
                        onClicked: menuItem.activate() }
                } }
        }
        }
        Rectangle { anchors.left: parent.left; anchors.right: parent.right
            anchors.top: parent.top; height: 22; radius: Theme.radiusMenu
            visible: menuFlick.contentHeight > menuFlick.height
                     && menuFlick.contentY > 2
            gradient: Gradient {
                GradientStop { position: 0; color: Theme.glass }
                GradientStop { position: 1; color: "transparent" } }
            GlassUI.GlassIcon { name: "chevron-up"; width: 12; height: 12
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top; anchors.topMargin: 3
                haloColor: win.menuHalo; color: win.menuMuted }
            MouseArea { anchors.fill: parent
                onClicked: menuFlick.contentY = Math.max(0,
                    menuFlick.contentY - menuFlick.height + 28) } }
        // Bottom fade + chevron when more rows sit below (S5).
        Rectangle { anchors.left: parent.left; anchors.right: parent.right
            anchors.bottom: parent.bottom; height: 22; radius: Theme.radiusMenu
            visible: menuFlick.contentHeight > menuFlick.height
                     && menuFlick.contentY
                        < menuFlick.contentHeight - menuFlick.height - 2
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 1; color: Theme.glass } }
            GlassUI.GlassIcon { name: "chevron-down"; width: 12; height: 12
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom; anchors.bottomMargin: 3
                haloColor: win.menuHalo
                color: win.menuMuted }
            MouseArea { anchors.fill: parent
                onClicked: menuFlick.contentY = Math.min(
                    menuFlick.contentHeight - menuFlick.height,
                    menuFlick.contentY + menuFlick.height - 28) } }
    }

    GlassPanel { id: submenuPanel
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true
        backdropSurface: "menubar"; backdropAnchor: "full"
        visible: win.submenu.length > 0 || opacity > 0.01
        readonly property bool opensLeft: win.rtl
            ? menuPanel.x - width + 4 >= 6
            : menuPanel.x + menuPanel.width - 4 + width > win.width - 6
        x: opensLeft ? Math.max(6, menuPanel.x - width + 4)
                     : menuPanel.x + menuPanel.width - 4
        y: Math.max(32, Math.min(win.submenuY,
                   Screen.height - submenuPanel.height - 6))
        width: 244
        height: Math.min(subCol.implicitHeight + 12,
                         Math.max(120, Screen.height - 48))
        radius: Theme.radiusMenu
        color: Theme.glass
        opacity: win.submenu.length > 0 ? 1 : 0
        scale: win.submenu.length > 0 ? 1 : 0.97
        transformOrigin: opensLeft ? Item.TopRight : Item.TopLeft
        // Geometry snaps (see menuPanel: no glide trail).
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? 0
                : win.submenu.length > 0 ? Theme.popInMs : Theme.popOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation { duration: win.submenu.length > 0
                              ? Theme.popInMs : Theme.popOutMs
                              easing.type: Easing.OutQuint } }
        Rectangle { id: subPill; x: 6; width: submenuPanel.width - 12
            height: 28
            radius: Theme.radiusChip; color: Theme.accent
            y: 6 + win.itemY(win.shownSubmenu, win.subHighlightRow)
               - subFlick.contentY
            opacity: win.submenu.length > 0 && win.subHighlight >= 0 ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.reduceMotion ? 0 : Theme.hoverMs } } }
        Flickable { id: subFlick; anchors.fill: parent
            anchors.margins: 6; clip: true
            contentHeight: subCol.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
        Column { id: subCol; width: subFlick.width; spacing: 0
            Repeater { model: win.shownSubmenu
                Item { id: subItem; required property var modelData
                       required property int index
                    width: subCol.width
                    height: subItem.modelData.sep ? 9 : 28
                    opacity: subItem.modelData.enabled === false
                             ? Theme.menuDisabledOpacity : 1
                    // Same Accessible treatment as the main menu
                    // rows above; press and click share activate().
                    function activate() {
                        if (subItem.modelData.enabled !== false
                                && !subItem.modelData.sep
                                && !ShellState.locked)
                            win.run(subItem.modelData.action,
                                    subItem.modelData.dbusId) }
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: subItem.modelData.label || ""
                    Accessible.checkable:
                        subItem.modelData.checked !== undefined
                    Accessible.checked:
                        subItem.modelData.checked === true
                    Accessible.description: {
                        var parts = []
                        if (subItem.modelData.enabled === false)
                            parts.push(qsTr("Unavailable"))
                        if (subItem.modelData.detail)
                            parts.push(subItem.modelData.detail)
                        if (win.subHighlight === subItem.index
                                && subItem.modelData.enabled !== false)
                            parts.push(qsTr("Highlighted"))
                        return parts.join(", ") }
                    Accessible.focusable: true
                    Accessible.focused: win.subHighlight === subItem.index
                    Accessible.onPressAction: subItem.activate()
                    Loader { anchors.left: parent.left; anchors.leftMargin: 7
                           anchors.verticalCenter: parent.verticalCenter
                           active: subItem.modelData.checked === true
                           sourceComponent: GlassUI.GlassIcon {
                               name: "check"; width: 13; height: 13
                               haloColor: win.subHighlight === subItem.index
                                      && subItem.modelData.enabled !== false
                                      ? "transparent" : win.menuHalo
                               color: win.subHighlight === subItem.index
                                      ? "white" : Theme.text } }
                    Loader { anchors.left: parent.left
                           anchors.leftMargin: 25
                           anchors.verticalCenter: parent.verticalCenter
                           active: true
                           sourceComponent: GlassUI.GlassIcon {
                               name: win.glyphFor(subItem.modelData)
                               width: 15; height: 15
                               haloColor: win.subHighlight === subItem.index
                                      && subItem.modelData.enabled !== false
                                      ? "transparent" : win.menuHalo
                               color: win.subHighlight === subItem.index
                                      && subItem.modelData.enabled !== false
                                      ? "white" : Theme.text } }
                    Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 48
                           anchors.right: parent.right
                           anchors.rightMargin: 84; elide: Text.ElideRight
                           anchors.verticalCenter: parent.verticalCenter
                           text: subItem.modelData.label || ""
                           color: win.subHighlight === subItem.index
                                  && subItem.modelData.enabled !== false
                                  ? "white" : Theme.text
                           style: win.subHighlight === subItem.index
                                  && subItem.modelData.enabled !== false
                                  ? Text.Normal : win.menuTextStyle
                           styleColor: win.menuHalo
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           font.weight: Font.Normal }
                    Text { textFormat: Text.PlainText; anchors.right: parent.right; anchors.rightMargin: 10
                           anchors.verticalCenter: parent.verticalCenter
                           width: 74; elide: Text.ElideRight
                           horizontalAlignment: Text.AlignRight
                           text: subItem.modelData.shortcut
                                 || subItem.modelData.detail || ""
                           color: subItem.modelData.enabled === false
                                  ? Theme.text
                                  : win.subHighlight === subItem.index
                                  ? Qt.rgba(1,1,1,0.75) : win.menuMuted
                           style: win.subHighlight === subItem.index
                                  && subItem.modelData.enabled !== false
                                  ? Text.Normal : win.menuTextStyle
                           styleColor: win.menuHalo
                           font.family: Theme.font; font.pixelSize: Theme.subhead
                           font.weight: win.menuMutedWeight }
                    DwellArea { anchors.fill: parent
                        enabled: win.submenu.length > 0
                                 && !subItem.modelData.sep
                        dwellArmed: win.submenu.length > 0
                            && subItem.modelData.enabled !== false
                        dwellBarColor: win.subHighlight === subItem.index
                                       ? "white" : Theme.focusRing
                        onEntered: { if (subItem.modelData.enabled
                                             === false
                                         || subItem.modelData.sep) return
                                     submenuCloseTimer.stop()
                                     win.subHighlight = subItem.index }
                        onDwellActivated: subItem.activate()
                        onClicked: subItem.activate() } } }
        }
        }
    }
}
