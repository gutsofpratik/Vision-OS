import QtQuick
import QtQml
import GlassShell
// Root: each child is a layer-shell Window configured in main.cpp by objectName.
Item {
    id: root
    Wallpaper { id: wallpaper }
    StageStrip { id: stageStripSurface }
    MenuBar { id: menuBar }
    Dock { id: dock }
    // Lazy overlay panels (Dec 20 23:20 lane A, startup
    // crash-loop): Search/Launcher/ControlCentre/
    // Notifications/Widgets/Accessibility are ~6,000 lines
    // of QML that engine.load() used to instantiate (plus
    // their backdrop canvases) before the first frame or
    // heartbeat tick -- on a cold slow VM that alone could
    // outlast the supervisor deadline, restart, and repeat
    // forever. Each panel now loads on first open
    // (asynchronous incubation spreads creation across
    // frames, heartbeat keeps ticking), stays loaded after
    // (item !== null latch, panel state preserved), and is
    // layer-configured on creation via SurfaceHost -- the
    // same pattern as the per-output lock surfaces below.
    // BannerToasts stays eager: banners must show on arrival.
    // An idle timer prewarms panels one by one well after
    // the desktop settles, so first open is still primed.
    Loader { id: searchLoader; asynchronous: true
        property bool prewarm: false
        active: ShellState.searchOpen || prewarm || item !== null
        source: "SearchOverlay.qml"
        onLoaded: SurfaceHost.configure(item) }
    Loader { id: launcherLoader; asynchronous: true
        property bool prewarm: false
        active: ShellState.launcherOpen || prewarm || item !== null
        source: "Launcher.qml"
        onLoaded: SurfaceHost.configure(item) }
    Loader { id: controlCentreLoader; asynchronous: true
        property bool prewarm: false
        active: ShellState.controlCentreOpen || prewarm
            || item !== null
        source: "ControlCentre.qml"
        onLoaded: SurfaceHost.configure(item) }
    Loader { id: notificationsLoader; asynchronous: true
        property bool prewarm: false
        active: ShellState.notificationsOpen || prewarm
            || item !== null
        source: "NotificationCentre.qml"
        onLoaded: SurfaceHost.configure(item) }
    Loader { id: widgetsLoader; asynchronous: true
        property bool prewarm: false
        active: ShellState.widgetsOpen || prewarm || item !== null
        source: "WidgetsPanel.qml"
        onLoaded: SurfaceHost.configure(item) }
    Loader { id: accessibilityLoader; asynchronous: true
        property bool prewarm: false
        active: ShellState.accessibilityOpen || prewarm
            || item !== null
        source: "AccessibilityPanel.qml"
        onLoaded: SurfaceHost.configure(item) }
    // Idle prewarm: one panel every 6 s starting 20 s after
    // load, never while locked (lock surfaces own the
    // machine then; the tick retries after unlock). Async
    // incubation means this never freezes the GUI thread.
    // Lane F Dec 22: first prewarm at 45 s, then 20 s apart
    // (was 8 s / 4 s). On a starved VM the shell is still
    // painting first frames / answering first clicks at 8 s;
    // async panel incubation + backdrop paints then competed
    // with the GUI thread and the watchdog killed the shell
    // mid-open. Prewarm is an optimisation, never urgent.
    Timer { interval: 45000; repeat: true
            // Lane H: no panel prewarm on software/VM
            // graphics -- hidden Search/CC delegates +
            // icons held RSS/CPU before first click and
            // starved the very opens prewarm meant to
            // speed up (gen647). First open loads async.
            running: !ShellState.locked
                     && !ShellPrefs.softwareGlass()
        property int step: 0
        onTriggered: {
            if (ShellState.locked) return
            // Only Search + CC prewarm (Pratik VMware Dec 21
            // 23:20 lag/crash): prewarming all six panels held
            // ~6k lines QML + backdrop canvases in RAM and
            // spiked CPU after every login on VM-class GPUs.
            // The rest load async on first open.
            var loaders = [searchLoader, controlCentreLoader]
            if (step >= loaders.length) { stop(); return }
            interval = 20000
            loaders[step++].prewarm = true
            if (step >= loaders.length) stop()
        } }
    // First-run hello: once per installed user (marker in
    // state, written on finish only). Never while locked --
    // the lock owns the machine then; it appears after
    // unlock instead. Live session: welcomeDone() is true.
    Loader { id: welcomeLoader; asynchronous: true
        active: !ShellPrefs.welcomeDone() && !ShellState.locked
        source: "WelcomeHello.qml"
        onLoaded: SurfaceHost.configure(item) }
    BannerToasts {}
    // Invisible-lock watchdog (Pratik Dec 21 23:20 IST):
    // locked=true with no lock surface presented is the worst
    // state -- desktop visible, every panel toggle refused,
    // Dock/MenuBar faded, nothing to authenticate against.
    // A real lock presents within a frame or two; give slow
    // VMs 8 s, then force-unlock and log it. Never silent,
    // never a dead desktop. (Fresh-login stale markers are
    // cleared by the supervisor before the shell starts;
    // this covers every other path into the state.)
    Timer { interval: 1000; repeat: true; running: true
        property int lockedSecs: 0
        onTriggered: {
            if (!ShellState.locked) { lockedSecs = 0; return }
            if (System.lockSurfacePresented()) {
                lockedSecs = 0; return }
            if (++lockedSecs >= 8) {
                System.logShellEvent(
                    "invisible lock: no lock surface presented"
                    + " in 8s, force-unlocking")
                lockedSecs = 0
                ShellState.locked = false
            }
        } }
    // One lock surface per output: a single LockScreen only
    // covered the primary monitor, leaving every other output's
    // desktop/app windows visible and usable while locked.
    // Qt.application.screens tracks hotplug, so an output
    // connected while locked gets its lock surface (visible,
    // because ShellState.locked is already true) as it appears,
    // and a removed output's surface is destroyed with it.
    Instantiator {
        id: lockSurfaces
        model: Qt.application.screens
        delegate: LockScreen { screen: modelData }
        onObjectAdded: (index, object) =>
            LockSurfaces.configure(object)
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
        // Legacy-default migration, shell side (glass-ui apps
        // already do this in GlassPreferences): 0.55 was the
        // old shipped default, not a user Tinted pick. The
        // shell read it raw, so a VM that never opened a
        // glass-ui app since kept tintT ~0.60 -- dark-mode
        // Dock/panels firmed to a grey-dark slab at "Clear"
        // (Pratik Dec 20: Dock abhi bhi dark hai). Migrate
        // once, persist version+Clear like GlassPreferences;
        // a deliberate 0.55 re-pick afterwards (version key
        // present) is kept.
        if (isFinite(alpha) && Math.abs(alpha - 0.55) < 0.001
                && String(ShellPrefs.sharedGet(
                    "appearance/glassAlphaVersion", "")) === "") {
            alpha = 0.2
            ShellPrefs.sharedSet("appearance/glassAlpha", 0.2)
            ShellPrefs.sharedSet("appearance/glassAlphaVersion", 2)
        }
        // NaN alpha: alpha > 0 is false, so the old value stuck
        // forever; fall back to the Clear preset instead.
        Theme.glassAlpha = isFinite(alpha) && alpha > 0
            ? Math.min(0.95, Math.max(0.1, alpha)) : 0.2
        // Lane H: software/VM graphics also reduce motion
        // (springs/cascades keep every surface repainting
        // in software; panels must map instantly there).
        Theme.reduceMotion = ShellPrefs.softwareGlass() || asBool(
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
                      // Marker first (fail-closed crash recovery,
                      // lockstate.h). Ready is NOT assumed after
                      // a frame here: each LockScreen reports
                      // its own presented frame per output
                      // (noteLockSurfacePresented), and only
                      // full per-output proof lets the guard
                      // unmap (security P2-2).
                      System.noteLockState(ShellState.locked)
                      // Unlocking (PAM success) retires a failed
                      // logout/power message so the next lock
                      // never shows it stale (batch25 P1-A).
                      if (!ShellState.locked)
                          System.clearSessionActionMessage()
                      } }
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
        // Crash recovery BEFORE anything can paint unlocked:
        // if the previous shell died locked (marker / logind
        // LockedHint), this shell starts locked -- main.cpp
        // show()s the desktop surfaces only after load, so the
        // first frame is already the lock on every output.
        if (System.lockRecoveryNeeded()) ShellState.locked = true
        else System.playEarcon("startup")
        if (ShellPrefs.getString("qa/light", "") === "1") Theme.light = true
        var surface = ShellPrefs.getString("qa/surface", "")
        // QA surface opens never punch through a recovered lock.
        if (ShellState.locked) surface = surface === "lock" ? surface : ""
        if (surface === "search") ShellState.searchOpen = true
        else if (surface === "launcher") ShellState.launcherOpen = true
        else if (surface === "controlcentre") ShellState.controlCentreOpen = true
        else if (surface === "notifications") ShellState.notificationsOpen = true
        else if (surface === "widgets") ShellState.widgetsOpen = true
        else if (surface === "lock") ShellState.locked = true
        var menu = ShellState.locked ? ""
            : ShellPrefs.getString("qa/menu", "")
        // Anchor under the named title itself (openTitleById),
        // never a hardcoded x: qa/menu=menu:Go used to render
        // under Vision/Files. Titles refresh from FocusedApp,
        // so retry once on the next frame if not built yet.
        if (menu !== "") { menuBar.y = 40
            if (!menuBar.openTitleById(menu))
                Qt.callLater(function() { menuBar.openTitleById(menu) }) }
        var submenu = ShellPrefs.getString("qa/menu-submenu", "")
        if (submenu !== "" && !ShellState.locked) menuBar.openSubmenuFor(submenu)
        if (surface !== "" || menu !== "") {
            // Plain-window fallback has no anchors to size these surfaces.
            menuBar.width = 1600
            wallpaper.width = 1600; wallpaper.height = 1000
            for (var i = 0; i < lockSurfaces.count; ++i) {
                var lockWin = lockSurfaces.objectAt(i)
                if (lockWin) { lockWin.width = 1600; lockWin.height = 1000 }
            }
        }
        var pointer = ShellPrefs.getString("qa/dock-pointer", "")
        if (pointer !== "") dock.pointerX = parseFloat(pointer)
    }
}
