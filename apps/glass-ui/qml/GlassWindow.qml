pragma ComponentBehavior: Bound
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
//   * fullscreen (separate disc after green, Pratik Dec 18): true
//     fullscreen covering menu bar + Dock. Esc / F11 / disc again exits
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
//   * corners/shadow: transparent window + rounded hairline frame and
//     inner-edge shade in normal state, square in maximise/fullscreen.
//     True outer drop shadow needs compositor support (KWin shadow-only
//     decoration policy unverified); inner shade + hairline is the
//     honest client-side approximation, not faked as compositor shadow.
// Original component, no Apple/Microsoft assets.
Window {
    id: win
    flags: Qt.FramelessWindowHint
    color: "transparent"
    minimumWidth: 420
    minimumHeight: 320
    property int toolbarHeight: Theme.toolbarHeight
    property bool resizable: true
    property bool animateTransitions: true
    readonly property bool isMaximised: win.visibility === Window.Maximized
    readonly property bool isFullScreen: win.visibility === Window.FullScreen
    readonly property bool chromeActive: !win.isMaximised && !win.isFullScreen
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
    onAppMenusChanged: if (win.active) win._publishMenu()
    onAppNameChanged: if (win.active) win._publishMenu()
    onTitleChanged: if (win.active) win._publishMenu()
    property bool glassControls: true  // injected back/undo/redo capsule
    signal backRequested()
    signal undoRequested()
    signal redoRequested()
    signal menuAction(string actionId)
    function _publishMenu() {
        var id = win.appId !== "" ? win.appId
               : "org.glassos." + (win.title || "app").toLowerCase().replace(/[^a-z0-9]+/g, "-")
        var name = win.appName !== "" ? win.appName : (win.title || "App")
        GlassAppMenu.publishFocused(id, name, win.title,
            win.appMenus ? JSON.stringify(win.appMenus) : "",
            win.canBack, win.canUndo)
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
            else if (actionId === "minimise") win.minimiseWindow()
            else if (actionId === "zoom") win.toggleMaximised()
            else if (actionId === "fullscreen") win.toggleFullScreen()
            else if (actionId === "back") win.backRequested()
