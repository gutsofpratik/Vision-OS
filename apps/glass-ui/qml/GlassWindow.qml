// NO pragma ComponentBehavior: Bound here (same trap GlassIcon
// documents): on Qt 6.4 a Loader cannot instantiate ANY bound
// sourceComponent -- "Cannot instantiate bound component outside
// its creation context", item stays null, even for a self-contained
// component or one passed via a property/id Component (verified
// with a minimal harness, Dec 19). Under Bound every lazy piece
// below silently never existed: sheen, top rim, the eight resize
// edges, F11/Escape shortcuts, About dialog, fullscreen edge
// strips + hint pill, back/undo/redo capsule (4 warnings per
// resizable app at startup, 2 per fixed-size). Unbound, Loader
// captures of win.* work and the controls delegate's required
// modelData/index properties still bind (also verified). Keep
// accesses qualified (win./delegate id) so qmllint stays honest
// without the pragma. The win.* captures inside those components
// are exactly what qmllint calls unqualified access without Bound;
// they are deliberate and id-qualified, so silence only that check.
// qmllint disable unqualified
import QtQuick
import QtQuick.Window
// Self-import: forces the GlassUI plugin (C++ singletons GlassAppMenu
// / Prefs) to load; without it, a window whose app QML references no
// C++ type first gets "GlassAppMenu is not defined" and menu publish
// silently fails (found by Team7 harness, polish8).
import GlassUI
// First-party app window: ONE chrome, macOS-first. The app's own unified
// toolbar (TrafficLights top-left) IS the titlebar, so the window asks the
// compositor for no server-side decoration at all:
//   * Qt.FramelessWindowHint -> Qt Wayland requests client-side decoration
//     mode via xdg-decoration; KWin then draws no Breeze titlebar/frame.
//   * Belt and braces: profile/airootfs/etc/xdg/kwinrulesrc forces
//     decorationpolicy=none for org.glassos.* app-ids.
// Reimplemented here, once, for every app:
//   * drag: top toolbar strip (startSystemMove), under toolbar content;
//     double-click toggles maximise.
//   * resize: 6px edges / 14px corners (startSystemResize), off while
//     maximised/fullscreen.
//   * maximise (green): fills the WORK AREA (below menu bar, above Dock
//     -- both reserve layer-shell exclusive zones, so KWin's maximised
//     geometry excludes them). NEVER centre-only. Click again restores
//     the EXACT prior rectangle (saved here, not just compositor memory).
//   * fullscreen (green long-press/Option-click menu, or F11 —
//     exactly 3 traffic discs, never a separate fullscreen disc):
//     true fullscreen covering menu bar + Dock. Esc / F11 exits
//     to the exact prior state (normal rect, or maximised if it was).
//     Edge reveal contract: hovering the top/bottom 2px in fullscreen
//     emits edgeRevealRequested("top"/"bottom") once on entry and
//     edgeRevealEnded(edge) on exit, and shows a glass hint pill; the
//     SHELL owns menu bar/Dock surfaces and must slide them in on
//     Requested and back out on Ended (integration point for main/shell
//     team -- a client window cannot raise layer-shell surfaces itself).
//   * fixed-size utility windows set resizable:false (Calculator):
//     resize edges, double-click maximise, green and fullscreen all
//     become inert (discs grey via TrafficLights zoom/fullScreenEnabled);
//     exiting an already-fullscreen window always still works.
//   * motion spec (ALL apps, Team7 polish8): entrance on open AND on
//     restore-from-minimise, close/minimise via TrafficLights auto
//     actions, and ANY close() path is intercepted in onClosing below
//     so the 36 apps whose boilerplate handlers call win.close() /
//     win.showMinimized() directly still animate -- no per-app edit
//     needed (calculator-only motion is over). Apps with their own
//     onClosing guard (glass-text unsaved) keep it: QML runs the
//     derived handler, so that one app closes unanimated rather than
//     losing its guard -- migrate it to closeGuard() at integration.
//   * entrance fade+scale 0.985->1 (springMs OutCubic),
//     minimiseWindow() fade+scale 0.96+drop 28px (160ms) then the real
//     showMinimized(), closeWindow() fade+scale 0.98 (140ms) then the
//     real close(). All interruptible (a second call retargets from the
//     current values), no bounce, Reduce Motion = instant. The genie
//     into the Dock and the outer shadow remain compositor/shell jobs;
//     this is the honest client-side half, not faked as either.
//   * corners/shadow: transparent window + rounded hairline frame
//     and a bright top rim (video: light catches the top edge; the
//     old inner shade darkened the inside, the opposite read, and
//     is gone). Maximised keeps the BOTTOM radius (video 07:40
//     fill: top square against the menu bar, bottom corners still
//     rounded, Dock visible); true fullscreen is square. The big
//     soft outer drop shadow is compositor work: KWin 6.8 has a
//     shadow-only decoration policy ("Only shadow" in kcm_kwinrules,
//     "Always draw a server side drop shadow"), but its exact
//     kwinrulesrc value could not be verified from the archroot
//     binaries, so it is NOT guessed here -- profile kwinrulesrc
//     still forces decorationpolicy=none until the value is read
//     back from a VM. A client cannot paint outside its own
//     surface, so no fake shadow is drawn inside either.
// Original component, no Apple/Microsoft assets.
Window {
    id: win
    flags: Qt.FramelessWindowHint
    color: "transparent"
    minimumWidth: 420
    minimumHeight: 320
    property int toolbarHeight: Theme.toolbarHeight
    // Width of the transparent sidebar strip (sidebar + insets).
    // The pure content body does NOT paint under it, so the
    // sidebar glass shows the wallpaper/desktop through it --
    // only the sidebar is transparent (Pratik Dec 20, video
    // Finder f-0232). 0 = no sidebar, body fills the window.
    // real, not int: sidebar widths animate fractionally and
    // an int cut-out lagged the pane edge by up to 1px, leaving
    // a hairline wallpaper/opaque strip at the divider.
    property real sidebarPaneWidth: 0
    // batch1117 F1: same cut-out for a right inspector pane;
    // GlassSidebar registers its width itself when flush to
    // the right edge.
    property real sidebarRightPaneWidth: 0
    // Sidebar vibrancy (Pratik Dec 27, ALL apps): ask KWin to blur
    // behind the sidebar cut-out, mac-style. Without this the frost
    // fill sits over sharp wallpaper and alpha must stay slab-high.
    // One wiring here fixes every app that binds sidebarPaneWidth.
    function _syncSidebarBlur() {
        Theme.sidebarBlurAvailable = GlassBlur.available
        GlassBlur.apply(win,
            win._rtl ? win.sidebarRightPaneWidth : win.sidebarPaneWidth,
            win._rtl ? win.sidebarPaneWidth : win.sidebarRightPaneWidth,
            win.visible && !win.bodyTransparent && !Theme.solidGlass)
    }
    onSidebarPaneWidthChanged: win._syncSidebarBlur()
    onSidebarRightPaneWidthChanged: win._syncSidebarBlur()
    onWidthChanged: win._syncSidebarBlur()
    onHeightChanged: win._syncSidebarBlur()
    onBodyTransparentChanged: win._syncSidebarBlur()
    Connections { target: Theme
        function onSolidGlassChanged() { win._syncSidebarBlur() } }
    property bool resizable: true
    property bool animateTransitions: true
    // Overlay windows (Screenshot capture pill): the opaque
    // content body, frame, rim, resize edges, titlebar drag,
    // F11/Esc-fullscreen shortcuts and edge-reveal strips all
    // stand down, so the real screen shows through the
    // transparent window (dimmed by the app itself). Without
    // this, a capture overlay inside a GlassWindow is a black
    // slab with the selection trapped inside it (Pratik
    // Dec 23 photo). The app owns entering/leaving fullscreen
    // and Esc while this is on.
    property bool bodyTransparent: false
    readonly property bool isMaximised: win.visibility === Window.Maximized
    readonly property bool isFullScreen: win.visibility === Window.FullScreen
    readonly property bool chromeActive: !win.isMaximised && !win.isFullScreen
    // One radius binding shared by body/sheen/frame (was three
    // identical chromeActive ternaries re-evaluating per toggle).
    readonly property int _chromeRadius: win.isFullScreen
                                        ? 0 : Theme.windowRadius
    // Maximised: top square (flush under the menu bar), bottom
    // keeps the radius. Fullscreen: square everywhere.
    // Real + Behavior (batch852 F9): maximise/restore corner
    // shape eases with the geometry instead of snapping in one
    // frame; Reduce Motion keeps the instant snap.
    property real _topRadius: win.chromeActive
                              ? Theme.windowRadius : 0
    property real _bottomRadius: win._chromeRadius
    Behavior on _topRadius { enabled: !Theme.reduceMotion
        NumberAnimation { duration: Theme.springMs
                          easing.type: Easing.OutCubic } }
    Behavior on _bottomRadius { enabled: !Theme.reduceMotion
        NumberAnimation { duration: Theme.springMs
                          easing.type: Easing.OutCubic } }
    // Sidebar side follows layout direction (batch852 F3): LTR
    // divider left, RTL divider right -- the body cut-out and
    // its square divider corners mirror with it.
    readonly property bool _rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    // F1 corner clip is hardware-RHI only (see cornerclip.frag):
    // proven in onCompleted, off until then, never blank.
    property bool _hwGraphics: false
    // Per-corner Rectangle radii (topLeftRadius & friends) are
    // Qt 6.7+; assigning them on Qt 6.4 fails this whole type at
    // load and every app dies at startup. They cannot hide in an
    // inline Loader sourceComponent either -- the file compiles
    // whole regardless of active (verified on 6.4) -- and QML has
    // no Qt.version to gate on. So: feature-detect the property
    // on a throwaway Rectangle (clean, no warnings) and let the
    // chrome Loaders below pick between the native per-corner
    // rect and the 6.4-safe shifted-rect fallback by source.
    // The fallback file reproduces the exact same shape; see
    // GlassWindowCornerRect.qml.
    readonly property bool _perCornerRadius: {
        const probe = Qt.createQmlObject(
            "import QtQuick; Rectangle {}", win)
        const ok = probe !== null && "topLeftRadius" in probe
        if (probe) probe.destroy()
        return ok
    }
    readonly property string _cornerRectSource: win._perCornerRadius
        ? "GlassWindowCornerRectPerCorner.qml"
        : "GlassWindowCornerRect.qml"
    // Menu-bar compatibility layer: this window publishes itself to the
    // shell menu bar on activation (app name + menus + back/undo), no
    // per-app wiring. Set appId/appName/appMenus to customise; standard
    // actions are handled here, the rest arrive as menuAction(actionId).
    property string appId: ""
    property string appName: ""
    property var appMenus: null   // [{title, items:[{label,action,...}]}]
    property bool canBack: false
    property bool canUndo: false
    property bool canRedo: canUndo  // override when redo differs
    // Dynamic capability/menu changes republish live (previously only
    // on activation, so canUndo flipping mid-session never reached
    // the menu bar or the injected capsule state in the shell).
    onCanBackChanged: if (win.active) win._publishMenu()
    onCanUndoChanged: if (win.active) win._publishMenu()
    onCanRedoChanged: if (win.active) win._publishMenu()
    onAppMenusChanged: if (win.active) win._publishMenu()
    onAppNameChanged: if (win.active) win._publishMenu()
    onTitleChanged: if (win.active) win._publishMenu()
    property bool glassControls: true  // injected back/undo/redo capsule
    signal backRequested()
    signal undoRequested()
    signal redoRequested()
    signal menuAction(string actionId)
    // "<App> Settings…" (app menu, mac grammar): an app with its
    // own settings surface sets hasSettings and handles
    // settingsRequested; every other app gets the honest built-in
    // dialog below instead of a dead menu item.
    property bool hasSettings: false
    signal settingsRequested()
    // Publish is coalesced to one call per frame and the menus JSON
    // is cached by reference: canUndo flips while typing, and the old
    // path JSON.stringify'd the whole menu + hit D-Bus per keystroke.
    property bool _publishQueued: false
    property var _menusRef: null
    property string _menusJson: ""
    property string _menusName: "\0" // default Help label embeds it
    // Derived id/name cached by their inputs: canUndo flips while
    // typing republish per frame, and the slug regex + lowercase
    // ran on every one of those publishes for an unchanged title.
    // Identity cache keyed by the three inputs separately: the
    // old joined-string key allocated on every queued publish.
    property string _idAppId: "\0"
    property string _idAppName: ""
    property string _idTitle: ""
    property string _idCache: ""
    property string _nameCache: ""
    // --- Tiling (prototype grammar, Dec 23) -------------------
    // Columns3 titlebar button (right) + green hold/right-click
    // open the Tile menu; Window menu carries Fill/Centre/Tile
    // submenu/Return. Geometry itself is the KWin tile
    // manager's (shell InvokeTileAction): a Wayland client
    // cannot place its own window. Zones/labels/shortcuts are
    // the prototype's tileSubmenu exactly. _tileZone is this
    // window's last tile verb from its own button/menus, for
    // the in-window checkmark + Restore enablement; the menu
    // bar's state is patched by the shell from the KWin tile
    // manager's report (the truth for keyboard/drag tiling).
    property string _tileZone: ""
    function _tileSubmenuItems() {
        const zones = [
            ["left", qsTr("Left half"), "\u2303\u2325\u2190"],
            ["right", qsTr("Right half"), "\u2303\u2325\u2192"],
            ["third-l", qsTr("Left third"), ""],
            ["third-c", qsTr("Centre third"), ""],
            ["third-r", qsTr("Right third"), ""],
            ["tl", qsTr("Top-left quarter"), ""],
            ["tr", qsTr("Top-right quarter"), ""],
            ["bl", qsTr("Bottom-left quarter"), ""],
            ["br", qsTr("Bottom-right quarter"), ""],
            ["fill", qsTr("Fill"), "\u2303\u2325\u2191"],
            ["center", qsTr("Centre"), ""] ]
        const items = zones.map(z => {
            const it = { label: z[1], action: "app:tile-" + z[0] }
            if (z[2]) it.shortcut = z[2]
            if (win._tileZone === z[0]) it.checked = true
            return it })
        items.push({ sep: true })
        items.push({ label: qsTr("Pair with previous app"),
                     action: "app:tile-pair" })
        items.push({ label: qsTr("Restore previous size"),
                     action: "app:tile-restore",
                     enabled: win._tileZone !== "" })
        return items
    }
    function _windowMenuItems() {
        return [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Fill"), action: "app:tile-fill",
              shortcut: "\u2303\u2325\u2191" },
            { label: qsTr("Centre"), action: "app:tile-center" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" },
            { label: qsTr("Tile"), submenu: win._tileSubmenuItems() },
            { sep: true },
            { label: qsTr("Return to Previous Position"),
              action: "app:tile-restore",
              enabled: win._tileZone !== "" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ]
    }
    // Inject Fill/Centre/Tile/Return into an app-published
    // Window menu (every shipped app publishes one); apps that
    // already carry a Tile submenu are left alone. No Window
    // menu at all: append the standard one.
    function _withTileMenus(menus) {
        if (!menus) return null
        const out = menus.map(m => {
            if (m.title !== qsTr("Window") && m.title !== "Window")
                return m
            const items = (m.items || []).slice()
            const has = a => items.some(
                i => i.action === a || i.label === qsTr("Tile"))
            if (has("app:tile-left")) return m
            const extra = win._windowMenuItems().filter(i =>
                i.action === "app:tile-fill"
                || i.action === "app:tile-center"
                || i.label === qsTr("Tile")
                || i.action === "app:tile-restore")
            // After Full Screen when present, else at the end
            // (before a trailing Close Window).
            let at = items.findIndex(
                i => i.action === "app:fullscreen")
            if (at >= 0) at += 1
            else {
                at = items.findIndex(
                    i => i.action === "app:close")
                if (at < 0) at = items.length
            }
            items.splice(at, 0, ...extra)
            return { title: m.title, items: items }
        })
        if (!out.some(m => m.title === qsTr("Window")
                        || m.title === "Window"))
            out.push({ title: qsTr("Window"),
                       items: win._windowMenuItems() })
        return out
    }
    function tileWindow(zone) {
        if (!win.resizable) return
        if (win.isFullScreen && zone !== "restore")
            win.exitFullScreen()
        win._tileZone = zone === "restore" ? ""
                      : zone === "pair" ? "left" : zone
        GlassAppMenu.invokeTile(zone)
        win._publishMenu()
    }
    function _tileMenuModel() {
        return [
            { label: qsTr("Minimise"), id: "minimise" },
            { label: qsTr("Zoom"), id: "zoom" },
            { label: qsTr("Fill"), id: "tile-fill",
              shortcut: "\u2303\u2325\u2191" },
            { label: qsTr("Centre"), id: "tile-center" },
            { label: win.isFullScreen
                  ? qsTr("Exit Full Screen")
                  : qsTr("Full Screen"), id: "fullscreen" },
            { label: qsTr("Tile"), id: "tile",
              submenu: win._tileSubmenuItems().map(i =>
                  i.sep ? { separator: true }
                  : { label: i.label,
                      id: i.action.substring(4),
                      shortcut: i.shortcut || "",
                      checked: i.checked === true,
                      enabled: i.enabled !== false }) },
            { separator: true },
            { label: qsTr("Return to Previous Position"),
              id: "tile-restore",
              enabled: win._tileZone !== "" },
            { separator: true },
            { label: qsTr("Close Window"), id: "close",
              danger: true } ]
    }
    function openTileMenu(x, y) {
        if (!tileMenuLoader.item) tileMenuLoader.active = true
        const menu = tileMenuLoader.item
        if (!menu) return
        if (win.contentItem) menu.parent = win.contentItem
        menu.model = win._tileMenuModel()
        menu.openAt(x, y)
    }
    function _publishMenu() {
        if (win._publishQueued) return
        win._publishQueued = true
        // Named function, not a fresh closure: canUndo flips while
        // typing queue a publish per frame.
        Qt.callLater(win._doPublish)
    }
    function _doPublish() {
        win._publishQueued = false
        if (!win.active) return
        if (win._idAppId !== win.appId || win._idAppName !== win.appName
                || win._idTitle !== win.title) {
            win._idAppId = win.appId
            win._idAppName = win.appName
            win._idTitle = win.title
            win._idCache = win.appId !== "" ? win.appId
                : "org.glassos." + (win.title || "app").toLowerCase().replace(/[^a-z0-9]+/g, "-")
            win._nameCache = win.appName !== "" ? win.appName
                                                : (win.title || "App")
        }
        var id = win._idCache
        var name = win._nameCache
        if (win._menusRef !== win.appMenus || win._menusJson === ""
                || win._menusName !== name) {
            win._menusRef = win.appMenus
            win._menusName = name
            // Default macOS menus for apps without appMenus
            // (14 of 20 shipped): standard actions handled here.
            // Actions MUST carry the "app:" prefix -- the shell
            // menu bar routes only app:* to the focused app, so
            // the bare verbs published before Dec 19 (close/undo/
            // copy/minimise/about) were silently dropped and
            // Help > About <App> fell through to System
            // Information. Same grammar custom appMenus use.
            win._menusJson = JSON.stringify(win._withTileMenus(
                win.appMenus) || [
                { title: qsTr("File"), items: [
                    { label: qsTr("Close Window"), action: "app:close" } ] },
                { title: qsTr("Edit"), items: [
                    { label: qsTr("Undo"), action: "app:undo" },
                    { label: qsTr("Redo"), action: "app:redo" },
                    { sep: true },
                    { label: qsTr("Cut"), action: "app:cut" },
                    { label: qsTr("Copy"), action: "app:copy" },
                    { label: qsTr("Paste"), action: "app:paste" },
                    { label: qsTr("Select All"), action: "app:select-all" } ] },
                { title: qsTr("Window"), items: win._windowMenuItems() },
                { title: qsTr("Help"), items: [
                    { label: qsTr("About %1").arg(name),
                      action: "app:about" } ] } ])
        }
        GlassAppMenu.publishFocused(id, name, win.title, win._menusJson,
            win.canBack, win.canUndo, win.canRedo)
    }
    onActiveChanged: if (win.active) win._publishMenu()
    // Standard menu actions every app gets for free (compat layer):
    // window actions, back/undo/redo signals, About dialog, and the
    // Edit menu (undo/redo/cut/copy/paste/select-all fall back to the
    // focused text item, so generic Edit menus actually work in apps
    // that never wired them). Anything else -> menuAction(actionId);
    // appMenus items must use action:"app:<id>" so the shell routes
    // them here (shell strips the prefix).
    function _editFallback(actionId, item) {
        const f = item !== undefined ? item : win.activeFocusItem
        if (!f) return false
        if (actionId === "undo" && f.undo) { f.undo(); return true }
        if (actionId === "redo" && f.redo) { f.redo(); return true }
        if (actionId === "cut" && f.cut) { f.cut(); return true }
        if (actionId === "copy" && f.copy) { f.copy(); return true }
        if (actionId === "paste" && f.paste) { f.paste(); return true }
        if (actionId === "select-all" && f.selectAll) {
            f.selectAll(); return true }
        return false
    }
    Connections {
        target: GlassAppMenu
        function onActionInvoked(actionId) {
            if (actionId === "close") win.closeWindow()
            else if (actionId === "minimise" || actionId === "hide")
                // Hide <App> (app menu): mac hides every window
                // of the app; Glass apps are one window per
                // process, so minimise IS hide here -- the Dock
                // icon brings it back, same as mac.
                win.minimiseWindow()
            else if (actionId === "settings") {
                if (win.hasSettings) win.settingsRequested()
                else settingsLoader.openSettings()
            }
            else if (actionId === "zoom") win.toggleMaximised()
            else if (actionId.startsWith("tile-"))
                win.tileWindow(actionId.substring(5))
            else if (actionId === "fullscreen") win.toggleFullScreen()
            else if (actionId === "back") win.backRequested()
            else if (actionId === "about") aboutLoader.openAbout()
            else if ((actionId === "undo" || actionId === "redo")
                     && (win.canUndo || win.canRedo)) {
                // App declared undo: it owns it via the signals.
                if (actionId === "undo") win.undoRequested()
                else win.redoRequested()
            }
            else if (win._editFallback(actionId)) { /* handled */ }
            else if (actionId === "undo") win.undoRequested()
            else if (actionId === "redo") win.redoRequested()
            else win.menuAction(actionId)
        }
    }
    // Built-in About (Help > About <app> + app-name menu): one dialog
    // for every app, no per-app code. Honest text, no fake version.
    // About dialog is built on first use only: every app window was
    // instantiating a full dialog (backdrop, panel, buttons) at
    // startup for a surface most sessions never open.
    Loader {
        id: aboutLoader; z: 20000 // modal above app content
        anchors.fill: parent
        function openAbout() {
            if (!aboutLoader.item) aboutLoader.active = true
            if (aboutLoader.item) aboutLoader.item.open()
        }
        active: false
        sourceComponent: GlassDialog {
            title: win.appName !== "" ? win.appName : win.title
            glyph: "◉"
            message: qsTr("A Vision app. Part of the macOS-first, "
                          + "original-design Glass desktop.")
            confirmLabel: qsTr("OK")
            showCancel: false
        }
    }
    // Built-in "<App> Settings…" fallback (see hasSettings):
    // most Glass apps have no settings window of their own --
    // appearance/notifications/permissions live in Settings --
    // so say exactly that instead of the item doing nothing.
    Loader {
        id: settingsLoader; z: 20000 // modal above app content
        anchors.fill: parent
        function openSettings() {
            if (!settingsLoader.item) settingsLoader.active = true
            if (settingsLoader.item) settingsLoader.item.open()
        }
        active: false
        sourceComponent: GlassDialog {
            title: qsTr("%1 Settings").arg(
                win.appName !== "" ? win.appName : win.title)
            glyph: "⚙"
            message: qsTr("%1 has no separate settings window. "
                          + "Appearance, notifications and "
                          + "permissions live in Settings.")
                     .arg(win.appName !== "" ? win.appName : win.title)
            confirmLabel: qsTr("OK")
            showCancel: false
        }
    }
    signal edgeRevealRequested(string edge)
    signal edgeRevealEnded(string edge)

    // Exact-rect restore bookkeeping.
    property var _normalRect: null     // {x,y,width,height} before maximise
    property var _preFullRect: null
    property bool _preFullWasMaximised: false
    function _rect() { return { x: win.x, y: win.y,
                                width: win.width, height: win.height } }
    function _restore(r) {
        win.showNormal()
        if (r) { // size always applies; x/y apply where the compositor
                 // allows client placement (KWin also remembers it)
            win.width = r.width; win.height = r.height
            win.x = r.x; win.y = r.y
        }
    }

    function toggleMaximised() {
        if (win.isFullScreen) { win.exitFullScreen(); return }
        if (!win.resizable) return
        if (win.isMaximised) win._restore(win._normalRect)
        else { win._normalRect = win._rect(); win.showMaximized() }
    }
    function fillWorkArea() {
        if (!win.resizable) return
        if (win.isFullScreen) { // land maximised, keep exact-restore state
            win._preFullWasMaximised = true
            win.showMaximized(); return
        }
        if (!win.isMaximised) win._normalRect = win._rect()
        win.showMaximized()
    }
    function zoomWindow() { win.fillWorkArea() }
    function fullScreen() {
        if (win.isFullScreen || !win.resizable) return
        win._preFullWasMaximised = win.isMaximised
        win._preFullRect = win.isMaximised ? win._normalRect : win._rect()
        win.showFullScreen()
    }
    function exitFullScreen() {
        if (!win.isFullScreen) return
        if (win._preFullWasMaximised) win.showMaximized()
        else win._restore(win._preFullRect)
    }
    function toggleFullScreen() {
        if (win.isFullScreen) win.exitFullScreen()
        else win.fullScreen()
    }
    // F11 exists only where fullscreen is possible (fixed-size
    // windows carried a dead Shortcut for their whole life).
    Loader { active: (win.resizable || win.isFullScreen)
                     && !win.bodyTransparent
             sourceComponent: Shortcut { sequence: "F11"
                                         onActivated: win.toggleFullScreen() } }
    // Escape-to-exit exists only in fullscreen (its only use).
    Loader { active: win.isFullScreen && !win.bodyTransparent
             sourceComponent: Shortcut { sequence: "Escape"
                                         onActivated: win.exitFullScreen() } }

    // --- Entrance / minimise / close motion (see header spec) ----------
    // Animation objects are built only while a transition runs and
    // destroyed after it: every app window used to carry two
    // ParallelAnimations + five NumberAnimations for its whole life
    // to animate for ~300 ms at open/close.
    property var _entrance: null
    property var _exit: null
    readonly property bool _exitRunning: win._exit !== null
    property Component _entranceComponent: Component {
        ParallelAnimation {
            // Delay round 3: 190ms fade-from-0 read as launch
            // delay after the first frame (Pratik Dec 20). mac
            // windows land near-instant: start mostly present,
            // settle in 120ms. springMs still governs panes.
            NumberAnimation { target: win.contentItem; property: "opacity"
                              from: 0; to: 1
                              duration: Theme.reduceMotion ? 0 : 200
                              easing.type: Easing.OutQuint }
            NumberAnimation { target: win.contentItem; property: "scale"
                              from: 0.96; to: 1
                              duration: Theme.reduceMotion ? 0 : 220
                              easing.type: Easing.OutQuint }
            NumberAnimation { target: win.contentItem; property: "y"
                              from: 10; to: 0
                              duration: Theme.reduceMotion ? 0 : 220
                              easing.type: Easing.OutQuint }
            onFinished: win._entranceFinished()
        }
    }
    property Component _exitComponent: Component {
        ParallelAnimation {
            id: exitAnim
            property string action: "" // "minimise" | "close"
            NumberAnimation { target: win.contentItem; property: "opacity"
                              to: 0; easing.type: Easing.InQuint
                              duration: exitAnim.action === "close" ? 170 : 260 }
            NumberAnimation { target: win.contentItem; property: "scale"
                              easing.type: Easing.InQuint
                              to: exitAnim.action === "close" ? 0.96 : 0.82
                              duration: exitAnim.action === "close" ? 170 : 260 }
            NumberAnimation { target: win.contentItem; property: "y"
                              easing.type: Easing.InQuint
                              to: exitAnim.action === "close" ? 6 : 90
                              duration: exitAnim.action === "close" ? 170 : 260 }
            onFinished: win._exitFinished(exitAnim.action)
        }
    }
    function _destroyLater(anim) {
        if (anim)
            Qt.callLater(function() { anim.destroy() })
    }
    function _startEntrance() {
        if (!win._entrance)
            win._entrance = win._entranceComponent.createObject(win)
        if (win._entrance) {
            win._entrance.stop()
            win._entrance.start()
        }
    }
    function _stopEntrance() {
        if (win._entrance) {
            const anim = win._entrance
            win._entrance = null
            anim.stop()
            win._destroyLater(anim)
        }
    }
    function _entranceFinished() {
        const anim = win._entrance
        win._entrance = null
        win._destroyLater(anim)
    }
    function _exitFinished(action) {
        const anim = win._exit
        win._exit = null
        win._destroyLater(anim)
        if (action === "minimise") {
            win.showMinimized()
            win._resetContentTransform()
        } else if (action === "close") {
            win._closeApproved = true
            win.close()
        }
    }
    function _resetContentTransform() {
        win.contentItem.opacity = 1; win.contentItem.scale = 1
        win.contentItem.y = 0
    }
    function _exitWith(action) {
        // Gen740 app sweep: 20/22 apps desktop-only in
        // 22 s. Entrance fades from opacity 0 + scale
        // 0.96 + y 10 over 200 ms; on the software
        // backend every frame is a full-window raster +
        // resample, and under KWin/shell load a frame
        // takes seconds -- the window sits invisible
        // mid-entrance for minutes. Software graphics
        // (_hwGraphics false: same gate as the corner
        // clip / GlassSlab) gets instant transitions:
        // first frame is the settled window. GL
        // (incl. vmwgfx/llvmpipe) keeps full motion.
        if (!win.animateTransitions || Theme.reduceMotion
                || !win._hwGraphics) {
            if (action === "minimise") win.showMinimized()
            else { win._closeApproved = true; win.close() }
            return
        }
        win._stopEntrance()
        if (!win._exit)
            win._exit = win._exitComponent.createObject(win)
        if (win._exit) {
            win._exit.stop() // interruptible: retarget from current values
            win._exit.action = action
            win._exit.start()
        }
    }
    function minimiseWindow() { win._exitWith("minimise") }
    function closeWindow() { win._exitWith("close") }
    // Optional app guard: return false to veto a close (unsaved work).
    // Preferred over overriding onClosing, which would replace the
    // motion interception below.
    property var closeGuard: null
    property bool _closeApproved: false
    onClosing: function(close) {
        // Guard first: an approved (post-animation) close must still
        // be vetoable, and a veto restores the faded-out content.
        if (win.closeGuard && !win.closeGuard()) {
            close.accepted = false
            win._closeApproved = false
            win._resetContentTransform()
            return
        }
        if (win._closeApproved) { win._closeApproved = false; return }
        if (!win.animateTransitions || Theme.reduceMotion
                || !win._hwGraphics
                || !win.visible
                || win.visibility === Window.Minimized) return
        // Animate first, then really close (the exit animation sets approved).
        // A second close() during the exit just retargets it.
        close.accepted = false
        win._exitWith("close")
    }
    // F1 corner clip (cornerclip.frag): content layer masked by
    // the same radii as body/frame. Hardware RHI only -- under
    // software RHI a ShaderEffect renders nothing and the whole
    // window would vanish, so there the layer never enables.
    Component { id: cornerClipEffect
        ShaderEffect {
            fragmentShader: "qrc:/glass-ui/shaders/cornerclip.frag.qsb"
            property variant source
            property size itemSize: Qt.size(win.width, win.height)
            property real topR: win._topRadius
            property real bottomR: win._bottomRadius
            onStatusChanged: if (status === ShaderEffect.Error)
                                 win._hwGraphics = false
        } }
    Binding { target: win.contentItem.layer; property: "enabled"
              value: win._hwGraphics && !win.bodyTransparent
                     && (win._topRadius > 0 || win._bottomRadius > 0) }
    Component.onCompleted: {
        win._syncSidebarBlur()
        const api = win.contentItem.GraphicsInfo
                    ? win.contentItem.GraphicsInfo.api
                    : GraphicsInfo.Unknown
        const hw = api !== GraphicsInfo.Software
                   && api !== GraphicsInfo.NullRhi
                   && api !== GraphicsInfo.Unknown
        // App-paint root (gen746): entrance/exit here were
        // already instant on software, but every internal
        // Theme duration (dialog/sheet/popover/menu/sidebar/
        // spring/fade) still animated -- each frame a
        // full-window software raster queued behind KWin
        // llvmpipe, so app windows sat invisible/unpainted
        // for minutes in QEMU while Desktop/CC/Spotlight
        // (shell Theme, gen740 snap) painted. Publish the
        // same graphics truth to Theme so its durations
        // snap to 0 on software only; GL keeps full motion.
        if (!hw) Theme.softwareGlass = true
        if (hw) { // effect first, then enable (never a blank frame)
            win.contentItem.layer.effect =
                cornerClipEffect.createObject(win.contentItem)
            win.contentItem.layer.smooth = true
            win._hwGraphics = true
        }
        win.contentItem.transformOrigin = Item.Center
        if (win.animateTransitions && !Theme.reduceMotion
                && win._hwGraphics && win.visible)
            win._startEntrance()
    }
    property int _prevVisibility: Window.Hidden
    onVisibilityChanged: {
        // Restore from Dock/minimise gets the entrance motion too
        // (visible never toggles for minimise, so onVisibleChanged
        // alone missed it in every app).
        const was = win._prevVisibility
        win._prevVisibility = win.visibility
        if (was === Window.Minimized
                && win.visibility !== Window.Minimized
                && win.animateTransitions && !Theme.reduceMotion
                && win._hwGraphics
                && !win._exitRunning) {
            win._resetContentTransform()
            win._startEntrance()
        }
    }
    onVisibleChanged: {
        win._syncSidebarBlur()
        // Re-showing a window closed via closeWindow() must not come
        // back invisible (exit left contentItem at opacity 0).
        if (win.visible && win.contentItem.opacity < 1
                && !win._exitRunning) {
            win._resetContentTransform()
            if (win.animateTransitions && !Theme.reduceMotion
                    && win._hwGraphics)
                win._startEntrance()
        }
    }

    // --- Liquid Glass body: translucent, wallpaper through -------------
    // Body/sheen/frame are GlassWindowCornerRect[PerCorner] via
    // Loader source (see _perCornerRadius above): native
    // per-corner radii on Qt >= 6.7, exact-shape fallback below.
    // The rects read _topRadius/_bottomRadius off this window
    // themselves; only fill/border are bound here. Gradients are
    // window properties so the Binding can hand them over whole.
    // Flat pure content surface (Pratik Dec 20): white light /
    // dark charcoal, opaque, NO gradient band and NO sheen wash
    // over the content -- only the sidebar pane is transparent.
    // INVARIANT (batch852 F6): both stops stay flat
    // contentSurface. The Qt<6.7 fallback rect's gradient spans
    // height+offset shifted up while the per-corner rect's spans
    // the item height, so the first non-flat body gradient would
    // make Qt 6.4 and Qt>=6.7 windows visibly differ maximised.
    // A non-flat body needs the fallback offset compensated first.
    property Gradient _bodyGradient: Gradient {
        GradientStop { position: 0; color: Theme.contentSurface }
        GradientStop { position: 1; color: Theme.contentSurface } }
    // Body paints the CONTENT surface only: it is cut out under
    // the sidebar pane (sidebarPaneWidth) so the sidebar is the
    // one transparent pane and wallpaper colour bleeds through
    // its frost (video f-0232 pink->cream cast, f-0386 dark).
    // Painting the opaque body under the sidebar (the a0e0e29c
    // "integrated" change) made the sidebar a flat tinted slab
    // no alpha could fix -- Pratik Dec 20: "sidebar connected,
    // nothing new". Sidebar stays flush attached (no floating
    // pane, no gap); only the material differs.
    Loader { id: bodyLoader; anchors.fill: parent; z: -10
        visible: !win.bodyTransparent
        // Body cut out under sidebar/inspector panes (F3):
        // divider side square (radius 0), outer side keeps
        // the window radius -- typed per-corner inputs, no
        // square-off strip overpainting (Dec 26 strip).
        anchors.leftMargin: win._rtl ? win.sidebarRightPaneWidth
                                     : win.sidebarPaneWidth
        anchors.rightMargin: win._rtl ? win.sidebarPaneWidth
                                      : win.sidebarRightPaneWidth
        source: win._cornerRectSource
        Binding { target: bodyLoader.item; property: "gradient"
                  value: win._bodyGradient }
        Binding { target: bodyLoader.item; property: "tlRadius"
                  value: (win._rtl ? win.sidebarRightPaneWidth
                                   : win.sidebarPaneWidth) > 0
                         ? 0 : win._topRadius }
        Binding { target: bodyLoader.item; property: "blRadius"
                  value: (win._rtl ? win.sidebarRightPaneWidth
                                   : win.sidebarPaneWidth) > 0
                         ? 0 : win._bottomRadius }
        Binding { target: bodyLoader.item; property: "trRadius"
                  value: (win._rtl ? win.sidebarPaneWidth
                                   : win.sidebarRightPaneWidth) > 0
                         ? 0 : win._topRadius }
        Binding { target: bodyLoader.item; property: "brRadius"
                  value: (win._rtl ? win.sidebarPaneWidth
                                   : win.sidebarRightPaneWidth) > 0
                         ? 0 : win._bottomRadius } }
    // --- Rounded corners + hairline + inner shade (normal state) -------
    Loader {
        id: frameLoader
        // Invisible in fullscreen: visible:false drops the
        // full-screen scene node there instead of repainting a
        // transparent rect per resize. Maximised keeps it: the
        // bottom radius + hairline survive (see header spec).
        visible: !win.isFullScreen && !win.bodyTransparent
        // Below modals (20000), resize edges (9990) and edge
        // reveal (batch852 F7): the hairline is the window edge,
        // sheets/alerts reaching it paint over it and are clipped
        // by the F1 corner mask, never crossed by the frame.
        anchors.fill: parent; z: 9989
        source: win._cornerRectSource
        Binding { target: frameLoader.item; property: "color"
                  value: "transparent" }
        Binding { target: frameLoader.item; property: "borderColor"
                  value: win.active ? Theme.hairline
                                    : Theme.inactiveHairline }
        Binding { target: frameLoader.item; property: "borderWidth"
                  value: Theme.hairlineWidth }
        Binding { target: frameLoader.item; property: "tlRadius"
                  value: win._topRadius }
        Binding { target: frameLoader.item; property: "trRadius"
                  value: win._topRadius }
        Binding { target: frameLoader.item; property: "blRadius"
                  value: win._bottomRadius }
        Binding { target: frameLoader.item; property: "brRadius"
                  value: win._bottomRadius }
    }
    // Dec 26: no painted bright top rim (fake border in
    // Pratik's window-corner photo); hairline frame only.
    // --- Fullscreen edge reveal -----------------------------------------
    // 4px strips with a 250ms dwell (2px instant strips fired on
    // every pass to the corner discs). On dwell: emit the signal
    // AND forward to the shell bridge when it grows the method --
    // GlassAppMenu is Team1's file, shell MenuBar/Dock are the
    // shell teams'; the guarded call means the listener can land
    // there without another GlassWindow change, and until then
    // nothing crashes and the hint pill (first reveal only) tells
    // the user the way out. Strips exist only in fullscreen.
    property bool _edgeHintShown: false
    function _edgeReveal(edge) {
        win.edgeRevealRequested(edge)
        if (GlassAppMenu.requestEdgeReveal)
            GlassAppMenu.requestEdgeReveal(edge)
        if (!win._edgeHintShown) {
            win._edgeHintShown = true
            hint.show(edge === "top"
                ? qsTr("Menu bar — Esc or F11 exits full screen")
                : qsTr("Dock — Esc or F11 exits full screen"))
        }
    }
    function _edgeRevealEnd(edge) {
        win.edgeRevealEnded(edge)
        if (GlassAppMenu.endEdgeReveal)
            GlassAppMenu.endEdgeReveal(edge)
        hint.hide()
    }
    Loader {
        anchors.fill: parent; z: 9990
        active: win.isFullScreen && !win.bodyTransparent
        sourceComponent: Item {
            MouseArea { anchors.top: parent.top; anchors.left: parent.left
                        anchors.right: parent.right; height: 4
                        hoverEnabled: true
                        acceptedButtons: Qt.NoButton // hover-only: never swallow edge clicks
                        onEntered: topDwell.restart()
                        onExited: { topDwell.stop()
                                    win._edgeRevealEnd("top") }
                Timer { id: topDwell; interval: 80
                        onTriggered: win._edgeReveal("top") } }
            MouseArea { anchors.bottom: parent.bottom; anchors.left: parent.left
                        anchors.right: parent.right; height: 4
                        hoverEnabled: true
                        acceptedButtons: Qt.NoButton // hover-only: never swallow edge clicks
                        onEntered: bottomDwell.restart()
                        onExited: { bottomDwell.stop()
                                    win._edgeRevealEnd("bottom") }
                Timer { id: bottomDwell; interval: 80
                        onTriggered: win._edgeReveal("bottom") } }
        }
    }
    // Hint pill built only in fullscreen (its only use): normal
    // windows carry no pill/Text/Timer at all.
    Loader {
        id: hint
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top; anchors.topMargin: 10; z: 99996
        active: win.isFullScreen && !win.bodyTransparent
        function show(t) { if (hint.item) hint.item.show(t) }
        function hide() { if (hint.item) hint.item.hide() }
        sourceComponent: Rectangle {
            property string label: ""
            function show(t) { label = t; opacity = 1; hintTimer.restart() }
            function hide() { hintTimer.stop(); opacity = 0 }
            width: hintText.implicitWidth + 28; height: 30; radius: 15
            color: Theme.glassStrong; border.color: Theme.hairline
            border.width: 1
            opacity: 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                                             : Theme.fadeMs } }
            Text { id: hintText; anchors.centerIn: parent; text: parent.label
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.fontSize }
            Timer { id: hintTimer; interval: 1600
                    onTriggered: parent.opacity = 0 }
        }
    }

    // --- Injected Glass custom controls (undo/redo ONLY) -----------
    // Back was removed Dec 23 (Pratik): it duplicated the real
    // toolbar back capsule (Settings had three backs with the
    // menu-bar pill, also removed). Every app owns its back in
    // its toolbar via GlassNavButtons; canBack now only feeds
    // the menu. Undo/redo stay: no toolbar home in Text yet.
    // Floating bottom-right capsule; opt out glassControls:false.
    // Capsule (3 Canvas icons + Repeater) built only when the app
    // actually declares back/undo/redo; most windows never pay for it.
    Loader {
        active: win.glassControls && (win.canUndo || win.canRedo)
        anchors.right: parent.right; anchors.rightMargin: 14
        anchors.bottom: parent.bottom; anchors.bottomMargin: 14; z: 9995
        sourceComponent: Rectangle {
        width: controlsRow.implicitWidth + 12; height: 32; radius: 16
        color: Theme.glassStrong; border.color: Theme.hairline; border.width: 1
        // Specular strip: direct rect (Loader+rect was two objects
        // for one strip; invisible under Reduce Transparency).
        Rectangle { visible: Theme.edgesOn
                    anchors.top: parent.top; anchors.topMargin: 1
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.leftMargin: Theme.specularInset
                    anchors.rightMargin: Theme.specularInset
                    height: 1; radius: 0.5; color: Theme.specular }
        Row { id: controlsRow; anchors.centerIn: parent; spacing: 2
            Repeater {
                // Static model: embedding win.canBack/canUndo/canRedo
                // recreated all three delegates (+ Canvas icons) on
                // every undo-state flip while typing.
                model: [
                    { icon: "undo", label: qsTr("Undo"), act: "undo" },
                    { icon: "redo", label: qsTr("Redo"), act: "redo" } ]
                delegate: Item {
                    id: ctl
                    required property var modelData
                    required property int index
                    // Fields cached once (modelData walks per
                    // canUndo flip while typing).
                    readonly property string _icon: modelData.icon
                    readonly property string _label: modelData.label
                    readonly property string _act: modelData.act
                    readonly property bool on: index === 0 ? win.canUndo
                                                           : win.canRedo
                    width: 34; height: 28
                    function activate() {
                        if (_act === "undo") win.undoRequested()
                        else win.redoRequested() }
                    Rectangle { anchors.fill: parent; radius: 14
                        color: !ctl.on ? "transparent"
                             : ctlArea.pressed ? Theme.sidebarSelectionHover
                             : ctlArea.containsMouse ? Theme.hover
                             : "transparent" }
                    scale: ctlArea.pressed && ctl.on && !Theme.reduceMotion
                           ? Theme.pressScaleIcon : 1
                    Behavior on scale { enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.pressMs } }
                    GlassIcon { anchors.centerIn: parent; width: 17; height: 17
                                name: ctl._icon
                                color: ctl.on ? Theme.text
                                              : Theme.disabledGlyph }
                    MouseArea { id: ctlArea; anchors.fill: parent
                                enabled: ctl.on
                                hoverEnabled: ctl.on
                                onClicked: ctl.activate() }
                    GlassTooltip { anchorPressed: ctlArea.pressed; text: ctl._label
                                   shown: ctlArea.containsMouse && ctl.on
                                   above: true }
                    Accessible.role: Accessible.Button
                    Accessible.name: ctl._label
                    Accessible.onPressAction: if (ctl.on) ctl.activate()
                }
            }
        }
        }
    }


    // Tile menu (Columns3 button + green hold/right-click):
    // prototype context menu -- Minimise/Zoom/Fill/Centre/
    // Full Screen/Tile submenu/Return/Close.
    Loader {
        id: tileMenuLoader
        visible: false
        active: false
        sourceComponent: GlassContextMenu {
            model: win._tileMenuModel()
            onTriggered: (index, id) => {
                if (id === "minimise") win.minimiseWindow()
                else if (id === "zoom") win.toggleMaximised()
                else if (id === "fullscreen") win.toggleFullScreen()
                else if (id === "close") win.closeWindow()
                else if (id.startsWith("tile-"))
                    win.tileWindow(id.substring(5))
            }
        }
    }
    // Columns3 Tile button, titlebar right (Pratik Dec 23:
    // the prototype align icon ON the window). Visible always
    // (not hover-only), 28px hit cell, exact prototype glyph.
    // RESERVE CONTRACT: this button is injected over every
    // app's toolbar at rightMargin 10, z 9995 -- every app's
    // own right toolbar cluster MUST end at rightMargin >= 54
    // or the two glyphs superimpose (Calculator mode button:
    // calculator + columns outlines 5px apart = the garbled/
    // doubled top-right icon Pratik reported Dec 26 AND Dec 27;
    // the Dec 26 glyph-geometry repair could not fix an overlap).
    // Guard: apps/glass-ui/tests/toolbar-tile-reserve-guard-test.py
    // Fixed-size windows grey it like the green disc.
    Rectangle {
        id: tileButton
        z: 9995
        visible: !win.isFullScreen
        width: 28; height: 28; radius: 8
        anchors.right: parent.right; anchors.rightMargin: 10
        anchors.top: parent.top
        anchors.topMargin: Math.max(4,
            (win.toolbarHeight - height) / 2)
        // Keyboard grammar (testing389 F1/F3/F4): tabbable
        // when resizable, Space arms on press / fires on
        // release, Return fires, Ctrl/Alt/Meta ignored,
        // Esc/focus-loss cancels, auto-repeat never refires;
        // focus ring only for keyboard navigation; pressed
        // (mouse or armed Space) paints stronger than hover,
        // drag-off un-highlights. 18px glyph centres exactly
        // in the 28 cell (margins 5/5, no half-pixel snap).
        property bool _spaceArmed: false
        readonly property bool _live: tileButton.enabled
            && win.resizable && tileButton.visible
        readonly property bool _focused: tileButton.activeFocus
            && tileButton._live && Theme.keyboardNavigation
        on_LiveChanged: if (!tileButton._live) {
            tileButton._spaceArmed = false
            if (tileButton.activeFocus) tileButton.focus = false
        }
        function _openTileMenu() {
            const p = tileButton.mapToItem(null, 0, 32)
            win.openTileMenu(p.x, p.y)
        }
        color: !win.resizable || !tileButton.enabled
            ? "transparent"
            : (tileBtnArea.pressed
                   && tileBtnArea.containsMouse)
                  || tileButton._spaceArmed
              ? Theme.sidebarSelectionHover
              : tileBtnArea.containsMouse
                ? Theme.hover : "transparent"
        border.color: tileButton._focused
            ? Theme.focusRing : "transparent"
        border.width: tileButton._focused ? 2 : 0
        TileColumnsIcon {
            anchors.centerIn: parent; width: 18; height: 18
            color: !win.resizable ? Theme.muted
                 : win.active ? Theme.text : Theme.muted
        }
        MouseArea {
            id: tileBtnArea
            anchors.fill: parent
            hoverEnabled: true
            enabled: win.resizable
            cursorShape: Qt.ArrowCursor
            onClicked: {
                Theme.noteMouseFocus()
                tileButton._openTileMenu()
            }
        }
        activeFocusOnTab: tileButton._live
        onActiveFocusChanged: {
            if (tileButton.activeFocus)
                Theme.noteFocusArrival()
            else
                tileButton._spaceArmed = false
        }
        Keys.onPressed: event => {
            Theme.noteKeyboard()
            if (!tileButton.enabled || !win.resizable) return
            if (event.modifiers & (Qt.ControlModifier
                    | Qt.AltModifier | Qt.MetaModifier)) return
            if (event.key === Qt.Key_Space) {
                if (!event.isAutoRepeat)
                    tileButton._spaceArmed = true
                event.accepted = true
            } else if (event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter) {
                if (!event.isAutoRepeat)
                    tileButton._openTileMenu()
                event.accepted = true
            } else if (event.key === Qt.Key_Escape
                    && tileButton._spaceArmed) {
                tileButton._spaceArmed = false
                event.accepted = true
            }
        }
        Keys.onReleased: event => {
            if (event.key !== Qt.Key_Space) return
            const armed = tileButton._spaceArmed
            tileButton._spaceArmed = false
            if (armed && tileButton.enabled && win.resizable
                    && !(event.modifiers
                         & (Qt.ControlModifier
                            | Qt.AltModifier
                            | Qt.MetaModifier))) {
                tileButton._openTileMenu()
                event.accepted = true
            }
        }
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Tile window")
        Accessible.onPressAction: if (win.resizable
                && tileButton.enabled)
            tileButton._openTileMenu()
    }

    // --- Titlebar drag (under toolbar content: empty space only) -------
    MouseArea {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: win.toolbarHeight
        z: -2
        acceptedButtons: Qt.LeftButton
        onPressed: if (!win.isFullScreen && !win.bodyTransparent)
                       win.startSystemMove()
        // Deferred: each press of the double-click also started
        // a system move; issuing maximise inside the same event
        // raced KWin's interactive-move grab teardown
        // (window-move crash audit Dec 23). callLater lands it
        // after the grab is gone. Fullscreen never toggles.
        onDoubleClicked: if (win.resizable && !win.isFullScreen
                             && !win.bodyTransparent)
                             Qt.callLater(function() {
                                 win.toggleMaximised() })
    }

    // --- Resize edges ---------------------------------------------------
    // Eight MouseAreas built while the window is resizable;
    // maximised/fullscreen only HIDES them (visible toggle).
    // Loader active used to follow chromeActive, so snap-to-top
    // / maximise mid-drag destroyed the MouseAreas -- possibly
    // the one holding the system-resize grab -- and restore
    // recreated them (window-move crash audit Dec 23).
    Loader {
        anchors.fill: parent; z: 9990
        active: win.resizable
        sourceComponent: Item {
        visible: win.chromeActive && !win.bodyTransparent
        MouseArea { anchors.left: parent.left; anchors.top: parent.top
            anchors.bottom: parent.bottom; width: 6; z: 9990
            cursorShape: Qt.SizeHorCursor
            onPressed: win.startSystemResize(Qt.LeftEdge) }
        MouseArea { anchors.right: parent.right; anchors.top: parent.top
            anchors.bottom: parent.bottom; width: 6; z: 9990
            cursorShape: Qt.SizeHorCursor
            onPressed: win.startSystemResize(Qt.RightEdge) }
        MouseArea { anchors.top: parent.top; anchors.left: parent.left
            anchors.right: parent.right; height: 6; z: 9990
            cursorShape: Qt.SizeVerCursor
            onPressed: win.startSystemResize(Qt.TopEdge) }
        MouseArea { anchors.bottom: parent.bottom; anchors.left: parent.left
            anchors.right: parent.right; height: 6; z: 9990
            cursorShape: Qt.SizeVerCursor
            onPressed: win.startSystemResize(Qt.BottomEdge) }
        MouseArea { anchors.top: parent.top; anchors.left: parent.left
            width: 14; height: 14; z: 9991
            cursorShape: Qt.SizeFDiagCursor
            onPressed: win.startSystemResize(Qt.TopEdge | Qt.LeftEdge) }
        MouseArea { anchors.top: parent.top; anchors.right: parent.right
            width: 14; height: 14; z: 9991
            cursorShape: Qt.SizeBDiagCursor
            onPressed: win.startSystemResize(Qt.TopEdge | Qt.RightEdge) }
        MouseArea { anchors.bottom: parent.bottom; anchors.left: parent.left
            width: 14; height: 14; z: 9991
            cursorShape: Qt.SizeBDiagCursor
            onPressed: win.startSystemResize(Qt.BottomEdge | Qt.LeftEdge) }
        MouseArea { anchors.bottom: parent.bottom; anchors.right: parent.right
            width: 14; height: 14; z: 9991
            cursorShape: Qt.SizeFDiagCursor
            onPressed: win.startSystemResize(Qt.BottomEdge | Qt.RightEdge) }
        }
    }
}
