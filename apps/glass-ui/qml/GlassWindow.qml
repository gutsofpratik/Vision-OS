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
    // One radius binding shared by body/sheen/frame (was three
    // identical chromeActive ternaries re-evaluating per toggle).
    readonly property int _chromeRadius: win.isFullScreen
                                        ? 0 : Theme.windowRadius
    // Maximised: top square (flush under the menu bar), bottom
    // keeps the radius (video 07:40 fill). Fullscreen: square.
    readonly property int _topRadius: win.chromeActive
                                      ? Theme.windowRadius : 0
    readonly property int _bottomRadius: win._chromeRadius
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
    // Publish is coalesced to one call per frame and the menus JSON
    // is cached by reference: canUndo flips while typing, and the old
    // path JSON.stringify'd the whole menu + hit D-Bus per keystroke.
    property bool _publishQueued: false
    property var _menusRef: null
    property string _menusJson: ""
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
            var slug = (win.title || "app").toLowerCase()
                .replace(/[^a-z0-9]+/g, "-")
                .replace(/^-+|-+$/g, "")
            win._idCache = win.appId !== "" ? win.appId
                : "org.glassos." + (slug !== "" ? slug : "app")
            win._nameCache = win.appName !== "" ? win.appName
                                                : (win.title || "App")
        }
        var id = win._idCache
        var name = win._nameCache
        if (win._menusRef !== win.appMenus) {
            win._menusRef = win.appMenus
            // Circular menu data must not throw out of the publish
            // path (it runs on the typing path via canUndo flips).
            try {
                win._menusJson = win.appMenus
                    ? JSON.stringify(win.appMenus) : ""
            } catch (e) {
                win._menusJson = ""
            }
        }
        GlassAppMenu.publishFocusedFrom(win, id, name, win.title,
            win._menusJson, win.canBack, win.canUndo, win.canRedo)
    }
    // appMenus mutated in place (same array reference) never
    // republished: the JSON cache is keyed by reference.
    // Callers that mutate instead of replacing call this.
    function refreshMenus() {
        win._menusRef = null
        if (win.active) win._publishMenu()
    }
    // Deactivate/close resigns THIS window's publish (token-
    // guarded in GlassAppMenu, so a newer same-app window that
    // already published keeps its menus). Nobody resigned
    // before: the menu bar kept a closed app's menus up.
    onActiveChanged: {
        if (win.active) win._publishMenu()
        else GlassAppMenu.resignFocusedFrom(win)
    }
    Component.onDestruction: GlassAppMenu.resignFocusedFrom(win)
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
        // Read-only fields: cut/paste/undo are no-ops there,
        // but returning true swallowed the action instead of
        // letting the app's menuAction handler see it.
        const ro = f.readOnly === true
        if (actionId === "undo" && f.undo && !ro) { f.undo(); return true }
        if (actionId === "redo" && f.redo && !ro) { f.redo(); return true }
        if (actionId === "cut" && f.cut && !ro) { f.cut(); return true }
        if (actionId === "copy" && f.copy) { f.copy(); return true }
        if (actionId === "paste" && f.paste && !ro) { f.paste(); return true }
        if (actionId === "select-all" && f.selectAll) {
            f.selectAll(); return true }
        return false
    }
    Connections {
        target: GlassAppMenu
        // Only the active window published itself to the menu bar;
        // inactive windows in the same process used to wake and
        // run close/minimise/zoom for another window's menu click.
        enabled: win.active
        function onActionInvoked(actionId) {
            if (actionId === "close") win.closeWindow()
            else if (actionId === "minimise") win.minimiseWindow()
            else if (actionId === "zoom") win.toggleMaximised()
            else if (actionId === "fullscreen") win.toggleFullScreen()
            else if (actionId === "back") win.backRequested()
            else if (actionId === "about") aboutLoader.openAbout()
            else if ((actionId === "undo" && win.canUndo)
                     || (actionId === "redo" && win.canRedo)) {
                // App declared this direction: it owns it via
                // the signal. (Either-flag gating fired undo
                // when only redo was live, and vice versa.)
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
        id: aboutLoader
        width: parent.width; height: parent.height
        function openAbout() {
            if (!aboutLoader.item) aboutLoader.active = true
            if (aboutLoader.item) aboutLoader.item.open()
        }
        active: false
        sourceComponent: GlassDialog {
            title: win.appName !== "" ? win.appName : win.title
            icon: "info"
            message: qsTr("A Vision app. Part of the macOS-first, "
                          + "original-design Glass desktop.")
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
    Loader { active: win.resizable || win.isFullScreen
             sourceComponent: Shortcut { sequence: "F11"
                                         onActivated: win.toggleFullScreen() } }
    // Escape-to-exit exists only in fullscreen (its only use).
    Loader { active: win.isFullScreen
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
            NumberAnimation { target: win.contentItem; property: "opacity"
                              from: 0; to: 1; duration: Theme.springMs
                              easing.type: Easing.OutCubic }
            NumberAnimation { target: win.contentItem; property: "scale"
                              from: 0.985; to: 1; duration: Theme.springMs
                              easing.type: Easing.OutCubic }
            onFinished: win._entranceFinished()
        }
    }
    property Component _exitComponent: Component {
        ParallelAnimation {
            id: exitAnim
            property string action: "" // "minimise" | "close"
            // RM-gated durations too, not just the _exitWith entry
            // gate: toggling Reduce Motion mid-exit must not let
            // the spatial scale/y legs run out their 140/160 ms.
            NumberAnimation { target: win.contentItem; property: "opacity"
                              to: 0; easing.type: Easing.OutCubic
                              duration: Theme.reduceMotion
                                  ? Theme.reduceMotionFadeMs
                                  : exitAnim.action === "close" ? 140 : 160 }
            NumberAnimation { target: win.contentItem; property: "scale"
                              easing.type: Easing.OutCubic
                              to: exitAnim.action === "close" ? 0.98 : 0.96
                              duration: Theme.reduceMotion ? 0
                                  : exitAnim.action === "close" ? 140 : 160 }
            NumberAnimation { target: win.contentItem; property: "y"
                              easing.type: Easing.OutCubic
                              to: exitAnim.action === "close" ? 0 : 28
                              duration: Theme.reduceMotion ? 0
                                  : exitAnim.action === "close" ? 140 : 160 }
            onFinished: win._exitFinished(exitAnim.action)
        }
    }
    property var _deadAnims: []
    function _destroyDead() {
        var list = win._deadAnims; win._deadAnims = []
        for (var i = 0; i < list.length; ++i) list[i].destroy()
    }
    function _destroyLater(anim) {
        if (anim) {
            win._deadAnims.push(anim)
            Qt.callLater(win._destroyDead) // named, no closure
        }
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
        if (!win.animateTransitions || Theme.reduceMotion) {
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
        } else {
            // Animation creation failed: never strand the close.
            if (action === "minimise") win.showMinimized()
            else { win._closeApproved = true; win.close() }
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
                || !win.visible
                || win.visibility === Window.Minimized) return
        // Animate first, then really close (the exit animation sets approved).
        // A second close() during the exit just retargets it.
        close.accepted = false
        win._exitWith("close")
    }
    Component.onCompleted: {
        win.contentItem.transformOrigin = Item.Center
        if (win.animateTransitions && !Theme.reduceMotion && win.visible)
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
                && !win._exitRunning) {
            win._resetContentTransform()
            win._startEntrance()
        }
    }
    onVisibleChanged: {
        // Re-showing a window closed via closeWindow() must not come
        // back invisible (exit left contentItem at opacity 0).
        if (win.visible && win.contentItem.opacity < 1
                && !win._exitRunning) {
            win._resetContentTransform()
            if (win.animateTransitions && !Theme.reduceMotion)
                win._startEntrance()
        }
    }

    // --- Liquid Glass body: translucent, wallpaper through -------------
    Rectangle { width: parent.width; height: parent.height; z: -10
        topLeftRadius: win._topRadius; topRightRadius: win._topRadius
        bottomLeftRadius: win._bottomRadius
        bottomRightRadius: win._bottomRadius
        gradient: Gradient { GradientStop { position: 0; color: Theme.windowBodyTop }
            GradientStop { position: 0.18; color: Theme.windowBody }
            GradientStop { position: 1; color: Theme.windowBody } } }
    // Sheen exists only with transparency on (Loader destroys it
    // under Reduce Transparency instead of an invisible gradient).
    Loader { width: parent.width; height: parent.height; z: -9
        active: Theme.edgesOn
        sourceComponent: Rectangle {
            width: parent.width; height: parent.height
            topLeftRadius: win._topRadius; topRightRadius: win._topRadius
            bottomLeftRadius: win._bottomRadius
            bottomRightRadius: win._bottomRadius
            gradient: Gradient { orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Theme.windowSheen }
                GradientStop { position: 0.45; color: "transparent" } } } }
    // --- Rounded corners + hairline + inner shade (normal state) -------
    Rectangle {
        // Invisible in maximise/fullscreen (radius 0, border 0):
        // visible:false drops the full-screen scene node there
        // instead of repainting a transparent rect per resize.
        visible: !win.isFullScreen
        width: parent.width; height: parent.height
        z: 99990; color: "transparent"
        topLeftRadius: win._topRadius; topRightRadius: win._topRadius
        bottomLeftRadius: win._bottomRadius
        bottomRightRadius: win._bottomRadius
        border.color: win.active ? Theme.hairline : Theme.separator
        border.width: 1 // visible only in chrome state (above)
        // No radius Behavior: border width already snaps with
        // chromeActive, and the animation object sat idle for the
        // window's whole life to fade one maximise toggle.
    }
    // Bright top rim: light catching the glass edge (video every
    // window). No inner shade -- darkening inside the top/bottom
    // edges read as the opposite of the reference and was the
    // fake-shadow substitute. The real outer drop shadow is
    // compositor work (KWin 6.8 shadow-only policy exists, exact
    // kwinrulesrc value unverified from archroot binaries, not
    // guessed). Normal chrome state only.
    Loader { x: Theme.windowRadius; y: 0
             width: parent.width - Theme.windowRadius * 2; height: 2
             z: 99989
        active: win.chromeActive && Theme.edgesOn
        sourceComponent: Rectangle {
            width: parent.width; height: 1; color: Theme.specular } }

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
        width: parent.width; height: parent.height; z: 9990
        active: win.isFullScreen
        sourceComponent: Item {
            MouseArea { width: parent.width; height: 4
                        hoverEnabled: true
                        onEntered: topDwell.restart()
                        onExited: { topDwell.stop()
                                    win._edgeRevealEnd("top") }
                Timer { id: topDwell; interval: 250
                        onTriggered: win._edgeReveal("top") } }
            MouseArea { y: parent.height - 4
                        width: parent.width; height: 4
                        hoverEnabled: true
                        onEntered: bottomDwell.restart()
                        onExited: { bottomDwell.stop()
                                    win._edgeRevealEnd("bottom") }
                Timer { id: bottomDwell; interval: 250
                        onTriggered: win._edgeReveal("bottom") } }
        }
    }
    // Hint pill built only in fullscreen (its only use): normal
    // windows carry no pill/Text/Timer at all.
    Loader {
        id: hint
        x: (parent.width - width) / 2; y: 10; z: 99996
        active: win.isFullScreen
        function show(t) { if (hint.item) hint.item.show(t) }
        function hide() { if (hint.item) hint.item.hide() }
        sourceComponent: Rectangle {
            property string label: ""
            function show(t) { label = t; opacity = 1; hintTimer.restart() }
            function hide() { hintTimer.stop(); opacity = 0 }
            width: Math.min(hintText.implicitWidth + 28,
                            Math.max(0, win.width - 24))
            height: 30; radius: 15
            color: Theme.glassStrong; border.color: Theme.hairline
            border.width: 1
            opacity: 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                                             : Theme.fadeMs } }
            Text { id: hintText; x: (parent.width - width) / 2
                   y: (parent.height - height) / 2; text: parent.label
                   width: Math.max(0, parent.width - 28)
                   elide: Text.ElideRight
                   horizontalAlignment: Text.AlignHCenter
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.fontSize }
            Timer { id: hintTimer; interval: 1600
                    onTriggered: parent.opacity = 0 }
        }
    }

    // --- Injected Glass custom controls (back/undo/redo) -------------
    // Part of the compatibility layer: appears automatically in every
    // Glass app that declares canBack/canUndo. Floating bottom-right
    // capsule (Team7 polish8: top-right collided with every app's
    // toolbar-right buttons, e.g. Mail Drafts/Compose/Account).
    // Apps opt out with glassControls:false.
    // Capsule (3 Canvas icons + Repeater) built only when the app
    // actually declares back/undo/redo; most windows never pay for it.
    Loader {
        active: win.glassControls && (win.canBack || win.canUndo || win.canRedo)
        x: parent.width - width - 14
        y: parent.height - height - 14; z: 9995
        sourceComponent: Rectangle {
        width: controlsRow.implicitWidth + 12; height: 32; radius: 16
        color: Theme.glassStrong; border.color: Theme.hairline; border.width: 1
        // Specular strip: direct rect (Loader+rect was two objects
        // for one strip; invisible under Reduce Transparency).
        Rectangle { visible: Theme.edgesOn
                    x: Theme.specularInset; y: 1
                    width: Math.max(0,
                        parent.width - Theme.specularInset * 2)
                    height: 1; radius: 0.5; color: Theme.specular }
        Row { id: controlsRow; x: (parent.width - width) / 2
              y: (parent.height - height) / 2; spacing: 2
            Repeater {
                // Static model: embedding win.canBack/canUndo/canRedo
                // recreated all three delegates (+ Canvas icons) on
                // every undo-state flip while typing.
                model: [
                    { icon: "chevron-left", label: qsTr("Back"), act: "back" },
                    { icon: "undo", label: qsTr("Undo"), act: "undo" },
                    { icon: "redo", label: qsTr("Redo"), act: "redo" } ]
                delegate: Item {
                    required property var modelData
                    required property int index
                    // Fields cached once (modelData walks per
                    // canUndo flip while typing).
                    readonly property string _icon: modelData.icon
                    readonly property string _label: modelData.label
                    readonly property string _act: modelData.act
                    readonly property bool on: index === 0 ? win.canBack
                                             : index === 1 ? win.canUndo
                                                           : win.canRedo
                    width: 28; height: 24
                    function activate() {
                        if (_act === "back") win.backRequested()
                        else if (_act === "undo") win.undoRequested()
                        else win.redoRequested() }
                    scale: ctlArea.pressed && on && !Theme.reduceMotion
                           ? Theme.pressScaleIcon : 1
                    Behavior on scale { enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.pressMs } }
                    // Keyboard parity (was pointer-only): Tab focus
                    // when live, Space/Return activate, accentText
                    // ring, tooltip on hover AND focus (450 ms
                    // settle, Dock pattern) above the capsule.
                    activeFocusOnTab: on
                    Keys.onPressed: event => {
                        Theme.keyboardFocus = true
                        if (!on || event.isAutoRepeat) return
                        if (event.key === Qt.Key_Space
                                || event.key === Qt.Key_Return
                                || event.key === Qt.Key_Enter) {
                            activate(); event.accepted = true
                        }
                    }
                    readonly property bool _tipWanted: on
                        && (ctlArea.containsMouse
                            || (activeFocus && Theme.keyboardFocus))
                    property bool _tipShown: false
                    on_TipWantedChanged: {
                        if (_tipWanted) ctlTipTimer.restart()
                        else { ctlTipTimer.stop(); _tipShown = false }
                    }
                    Timer { id: ctlTipTimer; interval: 450
                            onTriggered: if (_tipWanted)
                                             _tipShown = true }
                    Rectangle { anchors.fill: parent; anchors.margins: -1
                                visible: parent.activeFocus && on
                                         && Theme.keyboardFocus
                                radius: Theme.radiusRow; color: "transparent"
                                border.width: Theme.focusRingWidth
                                border.color: Theme.focusRing }
                    GlassIcon { x: (28 - 17) / 2; y: (24 - 17) / 2
                                width: 17; height: 17
                                name: _icon
                                color: on ? Theme.text : Theme.muted }
                    MouseArea { id: ctlArea; width: 28; height: 24
                                enabled: on; hoverEnabled: on
                                onPressed: Theme.keyboardFocus = false
                                onClicked: parent.activate() }
                    Rectangle { id: ctlTip; z: 999
                        visible: opacity > 0.01
                        opacity: _tipShown ? 1 : 0
                        Behavior on opacity { NumberAnimation {
                            duration: Theme.fadeMs } }
                        width: ctlTipText.implicitWidth + 20
                        height: Theme.tooltipH
                        radius: Theme.tooltipH / 2
                        // Clamp at the window's right edge: the
                        // capsule sits 14px from it, so a wide
                        // tooltip centred on Redo spilled past.
                        x: Math.min((parent.width - width) / 2,
                                    44 - width)
                        y: -height - 10
                        color: Theme.panelColor
                        border.color: Theme.hairline; border.width: 1
                        Text { id: ctlTipText; anchors.centerIn: parent
                               text: _label // carried: width/clamp
                               // must measure the real pill
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.callout } }
                    Accessible.role: Accessible.Button
                    Accessible.name: _label
                    Accessible.focusable: on
                    Accessible.onPressAction: if (on) activate()
                }
            }
        }
        }
    }

    // --- Titlebar drag (under toolbar content: empty space only) -------
    MouseArea {
        width: parent.width
        // Finite toolbar height: a caller NaN/negative made the
        // drag strip vanish (window undraggable, no error).
        height: isFinite(win.toolbarHeight)
                ? Math.max(0, win.toolbarHeight) : Theme.toolbarHeight
        z: -2
        acceptedButtons: Qt.LeftButton
        onPressed: if (!win.isFullScreen) win.startSystemMove()
        onDoubleClicked: if (win.resizable) win.toggleMaximised()
    }

    // --- Resize edges ---------------------------------------------------
    // Eight MouseAreas built only while resizing is possible;
    // maximised/fullscreen/fixed-size windows carry none of them.
    Loader {
        width: parent.width; height: parent.height; z: 9990
        active: win.chromeActive && win.resizable
        sourceComponent: Item {
        // x/y/width/height, not anchor sets re-evaluated per resize
        // frame on all eight areas while the window is dragged.
        MouseArea { width: 6; height: parent.height; z: 9990
            cursorShape: Qt.SizeHorCursor
            onPressed: win.startSystemResize(Qt.LeftEdge) }
        MouseArea { x: parent.width - 6; width: 6
            height: parent.height; z: 9990
            cursorShape: Qt.SizeHorCursor
            onPressed: win.startSystemResize(Qt.RightEdge) }
        MouseArea { width: parent.width; height: 6; z: 9990
            cursorShape: Qt.SizeVerCursor
            onPressed: win.startSystemResize(Qt.TopEdge) }
        MouseArea { y: parent.height - 6; width: parent.width
            height: 6; z: 9990
            cursorShape: Qt.SizeVerCursor
            onPressed: win.startSystemResize(Qt.BottomEdge) }
        MouseArea { width: 14; height: 14; z: 9991
            cursorShape: Qt.SizeFDiagCursor
            onPressed: win.startSystemResize(Qt.TopEdge | Qt.LeftEdge) }
        MouseArea { x: parent.width - 14; width: 14; height: 14; z: 9991
            cursorShape: Qt.SizeBDiagCursor
            onPressed: win.startSystemResize(Qt.TopEdge | Qt.RightEdge) }
        MouseArea { y: parent.height - 14; width: 14; height: 14; z: 9991
            cursorShape: Qt.SizeBDiagCursor
            onPressed: win.startSystemResize(Qt.BottomEdge | Qt.LeftEdge) }
        MouseArea { x: parent.width - 14; y: parent.height - 14
            width: 14; height: 14; z: 9991
            cursorShape: Qt.SizeFDiagCursor
            onPressed: win.startSystemResize(Qt.BottomEdge | Qt.RightEdge) }
        }
    }
}
