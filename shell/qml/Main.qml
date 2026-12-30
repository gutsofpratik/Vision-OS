import QtQuick
import QtQml
import GlassShell
// Root: each child is a layer-shell Window configured in main.cpp by objectName.
Item {
    id: root
    // Present-watch truth handoff (Dec 27 gen731.1 P0):
    // main.cpp read ShellState/FocusedApp via qmlTypeId
    // singletonInstance, which fails every tick (type id
    // -1), so its overlay guard never ran and it killed a
    // healthy shell under open overlays. Hand the actual
    // singleton objects to C++ as root properties instead.
    readonly property var presentWatchShellState: ShellState
    readonly property var presentWatchFocusedApp: FocusedApp
    Connections {
        target: Apps
        function onDesktopShortcut(id) {
            if (ShellState.locked || !ShellPrefs.welcomeDone()) return
            if (id === "lock") { ShellState.requestLock(); return }
            if (ShellState.systemDialogAction !== "") return
            if (id === "search") ShellState.toggleSearch()
            else if (id === "launcher") ShellState.toggleLauncher()
            else if (id === "control") ShellState.toggleControlCentre()
            else if (id === "notifications") ShellState.toggleNotifications()
            else {
                const commands = {files: "glass-files", settings: "glass-settings",
                                  monitor: "glass-monitor", capture: "glass-screenshot"}
                if (!commands[id]) return
                ShellState.closeOverlays()
                Apps.launchExec(commands[id])
            }
        }
    }
    Wallpaper { id: wallpaper }
    StageStrip { id: stageStripSurface }
    MenuBar { id: menuBar }
    Dock { id: dock }
    // First core frame releases hidden backdrop pre-warm
    // (Theme scheduler): pre-warm composites must never
    // compete with the desktop's first paint (gen734
    // desktop black >2 min, full paint ~4 min in QEMU).
    function corePresented() {
        if (Theme.shellPresented) return
        Theme.shellPresented = true
        _panelQueueTimer.restart()
    }
    Connections { target: wallpaper
        function onFrameSwapped() { root.corePresented() } }
    Connections { target: menuBar
        function onFrameSwapped() { root.corePresented() } }
    Connections { target: dock
        function onFrameSwapped() { root.corePresented() } }
    // Panels: DEFERRED asynchronous construction (gen745
    // paint-arch root). All six panels used to instantiate
    // synchronously inside engine.load() -- ~10,300 lines /
    // ~560 objects of Search+Launcher+CC+Notifications+
    // Widgets+Accessibility built on the GUI thread before
    // main.cpp could show() the core or enter app.exec(),
    // so the desktop's first frame queued behind panel
    // construction nobody had opened (gen745: ~110 s black
    // after login, cursor frozen, CC/Spotlight unpainted).
    // Panels now incubate one at a time, asynchronously
    // (creation sliced across event-loop turns, frames and
    // input drain between slices), starting only after the
    // first core frame presented; an open request for a
    // not-yet-ready panel jumps the queue and shows on
    // ready. This is NOT the Dec 22/23 Loader path that
    // never presented (gen648/gen659.1): no Loader, the
    // window is parented to root exactly like the old
    // persistent declaration, SurfaceHost.configure()
    // applies layer/anchors/keyboard before surfaceReady
    // lets visible:open map it, and the imperative
    // show()/requestActivate() sync below is unchanged.
    Component { id: searchComp; SearchOverlay {} }
    Component { id: launcherComp; Launcher {} }
    Component { id: controlCentreComp; ControlCentre {} }
    Component { id: notificationsComp; NotificationCentre {} }
    Component { id: widgetsComp; WidgetsPanel {} }
    Component { id: accessibilityComp; AccessibilityPanel {} }
    property var panels: ({})
    property var _panelIncubating: ({})
    property bool _panelQueueForced: false
    readonly property var _panelOrder: ["controlcentre",
        "search", "launcher", "notifications", "widgets",
        "accessibility"]
    function panelComponent(id) {
        return id === "search" ? searchComp
            : id === "launcher" ? launcherComp
            : id === "controlcentre" ? controlCentreComp
            : id === "notifications" ? notificationsComp
            : id === "widgets" ? widgetsComp
            : accessibilityComp
    }
    function ensurePanel(id) {
        if (root.panels[id] || root._panelIncubating[id])
            return
        root._panelIncubating[id] = true
        var t0 = Date.now()
        var inc = root.panelComponent(id).incubateObject(
            root, {}, Component.Asynchronous)
        // Incubation may complete synchronously inside
        // incubateObject() (small/already-compiled panel on
        // a fast host) before onStatusChanged is assigned;
        // check status after assigning or ready is lost and
        // the panel never registers (host-verified).
        var finished = false
        var finish = function(status) {
            if (finished) return
            if (status !== Component.Ready
                    && status !== Component.Error) return
            finished = true
            if (status === Component.Error) {
                delete root._panelIncubating[id]
                System.logShellEvent("panel " + id
                    + " incubation failed")
                _panelQueueTimer.restart()
                return
            }
            if (status !== Component.Ready) return
            var win = inc.object
            delete root._panelIncubating[id]
            var m = {}
            for (var k in root.panels) m[k] = root.panels[k]
            m[id] = win
            root.panels = m
            // Configure BEFORE surfaceReady: visible:open
            // must never map an unconfigured layer surface.
            SurfaceHost.configure(win)
            win.activeChanged.connect(function() {
                root.panelActiveChanged(id, win) })
            win.visibleChanged.connect(function() {
                root.panelVisibleChanged(id, win) })
            win.frameSwapped.connect(function() {
                root.panelFrameSwapped(id) })
            win.surfaceReady = true
            System.logShellEvent("panel " + id + " ready"
                + " incubation " + (Date.now() - t0) + "ms")
            // Open requested while incubating shows now;
            // otherwise this is a no-op sync.
            root.syncPanels()
            _panelQueueTimer.restart()
        }
        inc.onStatusChanged = finish
        if (inc.status === Component.Ready
                || inc.status === Component.Error)
            finish(inc.status)
    }
    // One panel at a time with a real gap on software
    // rendering: incubation slices already yield, the gap
    // guarantees frame/input windows between panels.
    Timer { id: _panelQueueTimer
            interval: Theme.softwareGlass ? 120 : 0
        onTriggered: {
            if (!Theme.shellPresented
                    && !root._panelQueueForced
                    && ShellState.openPanel === "")
                return
            for (var i = 0; i < root._panelOrder.length; ++i) {
                var id = root._panelOrder[i]
                if (!root.panels[id]
                        && !root._panelIncubating[id]) {
                    root.ensurePanel(id)
                    return
                }
            }
        } }
    // Fallback: if no core frame ever presents, panels
    // still incubate (open requests ensurePanel directly
    // regardless); construction must not wait forever on
    // the very paint failure it exists to relieve.
    Timer { interval: 5000; running: true
        onTriggered: { root._panelQueueForced = true
                       _panelQueueTimer.restart() } }
    // System dialog (Restart/Shut Down/Log Out): persistent
    // full-output surface like the panels, driven
    // imperatively below -- binding-only surfaces never
    // mapped in the VM (Dec 23 panel lesson).
    SystemDialog { id: systemDialog }
    TileMenu { id: tileMenu }
    // One dismiss/activate/log path for all six panels.
    // Losing activation while open = outside click;
    // ShellState.closePanel records it so the menu-bar
    // click that caused it cannot toggle-reopen. A panel
    // that never gained activation is not closed by
    // deactivation (toggle/Esc/click-away own that).
    property var _panelWasActive: ({})
    property var _panelOpenMs: ({})
    property var _panelRemapped: ({})
    property var _panelRemapping: ({})
    property var _panelRemapMs: ({})
    property var _panelWatchdogLogged: ({})
    property var _panelReconfigCount: ({})
    // F2 (batch994): deactivation is debounced and re-checked.
    // A transient loss (remap hide/show, system dialog or
    // welcome taking activation, Alt-Tab peek) must not read
    // as an outside click; a real one still closes ~250ms on.
    property var _outsidePending: ({})
    Timer { id: outsideCloseTimer; interval: 250
        onTriggered: {
            for (var id in root._outsidePending) {
                var win = root._outsidePending[id]
                // Gen744: a panel that has never presented
                // a frame (_panelOpenMs still set) cannot
                // have been outside-clicked away -- the
                // user has not seen it. Deactivation in
                // that window is the map/activation race
                // (Spotlight blacked the output, lost
                // activation, closed itself in 250 ms;
                // watchdog + overlay truth vanished and
                // typing/Esc went nowhere). Protect the
                // first 20 s / until first frame so the
                // panel watchdog can requestFrame +
                // requestActivate; Esc/toggle still close.
                var unpresented = root._panelOpenMs[id]
                    && Date.now() - root._panelOpenMs[id] < 20000
                if (ShellState.isOpen(id) && !win.active
                        && root._panelWasActive[id]
                        && !unpresented
                        && ShellState.systemDialogAction === ""
                        && !ShellState.locked
                        && !(welcomeLoader.item
                             && welcomeLoader.item.entered)) {
                    root._panelWasActive[id] = false
                    ShellState.closePanel(id, "outside")
                }
            }
            root._outsidePending = ({})
        } }
    function panelActiveChanged(id, win) {
        if (win.active) { _panelWasActive[id] = true; return }
        if (!ShellState.isOpen(id) || !_panelWasActive[id]) return
        if (ShellState.systemDialogAction !== ""
                || ShellState.locked
                || (welcomeLoader.item
                    && welcomeLoader.item.entered)) return
        if (_panelRemapMs[id]
                && Date.now() - _panelRemapMs[id] < 1000) return
        _outsidePending[id] = win
        outsideCloseTimer.restart()
    }
    function panelVisibleChanged(id, win) {
        System.logShellEvent("panel " + id + " visible="
            + win.visible + " size=" + win.width + "x"
            + win.height + " open=" + ShellState.isOpen(id))
        if (win.visible) {
            // Remap re-show keeps wasActive/openMs (F2): the
            // panel was already open, only its surface cycled.
            if (!_panelRemapping[id]) {
                _panelWasActive[id] = false
                _panelOpenMs[id] = Date.now()
                _panelWatchdogLogged[id] = false
                _panelReconfigCount[id] = 0
            }
            _panelRemapping[id] = false
            panelWatchTimer.restart()
            win.requestActivate()
        } else if (!root._panelRemapping[id]) {
            // F1: no state leaks into the next open.
            _panelOpenMs[id] = 0
            _panelWasActive[id] = false
            delete _outsidePending[id]
        }
    }
    function panelFrameSwapped(id) {
        if (_panelOpenMs[id]) {
            System.logShellEvent("panel " + id
                + " first-frame " + (Date.now()
                - _panelOpenMs[id]) + "ms")
            _panelOpenMs[id] = 0
        }
    }
    // Panel present watchdog (gen727.1 QEMU: Spotlight
    // clicks x3, no pill/card, desktop alive; CC and
    // Launcher presented in the same session). A panel
    // can be logically open + visible yet never present
    // a frame -- the same present-failure class the
    // core-surface watch in main.cpp recovers for
    // wallpaper/menubar/dock, which panels were not
    // covered by. Escalation in the timer below:
    // damage proof, then budgeted layer reconfigure,
    // retrying while open (gen735 black overlays);
    // a slow-but-presenting TCG panel that swaps
    // inside 8 s is untouched. Every step logs to
    // ~/.local/state/glass-shell.log (logShellEvent).
    Timer { id: panelWatchTimer; interval: 1000
            repeat: true
        onTriggered: {
            var pending = false
            var wins = root.panels
            for (var id in wins) {
                if (!root._panelOpenMs[id]
                        || !ShellState.isOpen(id))
                    continue
                var elapsed = Date.now() - root._panelOpenMs[id]
                // Gen735: one damage request then giving
                // up left CC/Spotlight black for minutes
                // (panel logically open, never presented).
                // Damage on a non-exposed window may never
                // commit, so escalate: requestFrame at 8s,
                // layer reconfigureFrame at 20s, then
                // reconfigure every 20s while the panel
                // stays open with no frame. Never give up
                // while open, never hide/show (unmap =
                // black frame, gen734), log throttled to
                // the escalation steps.
                pending = true
                var lastTry = root._panelRemapMs[id] || 0
                // Gen744 bound: a panel still unpresented
                // after two reconfigures + 60 s is holding
                // a black output hostage -- present-watch
                // defers core recovery while any overlay
                // is open, so this state was permanent
                // until Esc. Close it (logged, non-outside
                // reason so the next toggle is not
                // consumed); the close edge damages core
                // and the black-stall stages recover the
                // desktop. User can reopen immediately.
                if (elapsed > 60000
                        && (root._panelReconfigCount[id] || 0) >= 2) {
                    System.logShellEvent("panel " + id
                        + " no first frame in 60s after 2"
                        + " reconfigures, closing to recover"
                        + " desktop")
                    ShellState.closePanel(id, "watchdog")
                    continue
                }
                // Gen736: reconfigure-every-20s-forever fed
                // fresh layer-layout work to a KWin main
                // thread already hanging (reconfigs=6, no
                // paint, cursor frozen). First two retries
                // at 20 s, then back off to 5 min: a panel
                // that two reconfigures could not present
                // is behind a hung compositor, and recovery
                // attempts must stop competing with input.
                var tries = root._panelReconfigCount[id] || 0
                var retryMs = tries >= 2 ? 300000 : 20000
                if (elapsed > 8000
                        && Date.now() - lastTry > retryMs) {
                    root._panelRemapped[id] = true
                    root._panelRemapMs[id] = Date.now()
                    if (elapsed > 20000) {
                        root._panelReconfigCount[id] = tries + 1
                        System.logShellEvent("panel " + id
                            + " no first frame in "
                            + Math.round(elapsed / 1000)
                            + "s, reconfiguring")
                        SurfaceHost.reconfigureFrame(wins[id])
                    } else {
                        System.logShellEvent("panel " + id
                            + " no first frame in 8s,"
                            + " requesting frame")
                        SurfaceHost.requestFrame(wins[id])
                    }
                    wins[id].requestActivate()
                }
            }
            if (!pending) stop()
        } }
    // Panel active/visible/frameSwapped are connected in
    // ensurePanel() when each incubated window is ready.
    Connections { target: ShellState
        function onSystemDialogActionChanged() {
            if (ShellState.systemDialogAction !== "") {
                systemDialog.show()
                systemDialog.requestActivate()
            } else if (systemDialog.visible) {
                systemDialog.hide()
            }
            System.logShellEvent("systemdialog action=\""
                + ShellState.systemDialogAction + "\" visible="
                + systemDialog.visible)
            if (ShellState.systemDialogAction !== "") {
                systemDialogWatchTimer.sinceMs = Date.now()
                systemDialogWatchTimer.remapped = false
                systemDialogWatchTimer.restart()
            } else systemDialogWatchTimer.stop()
        } }
    // F10: same present-watchdog panels get. A dialog that
    // never maps must not silently swallow Restart/Shut
    // Down/Log Out while requestSystemDialog refuses retries:
    // remap once at 2s, then clear the action at 8s (logged)
    // so the user can ask again.
    Timer { id: systemDialogWatchTimer; interval: 1000
            repeat: true
        property real sinceMs: 0
        property bool remapped: false
        onTriggered: {
            if (ShellState.systemDialogAction === ""
                    || systemDialog.visible) { stop(); return }
            var elapsed = Date.now() - sinceMs
            if (!remapped && elapsed > 2000) {
                remapped = true
                System.logShellEvent("systemdialog no surface"
                    + " in 2s, remapping")
                SurfaceHost.requestFrame(systemDialog)
                systemDialog.requestActivate()
            } else if (elapsed > 15000) {
                System.logShellEvent("systemdialog no surface"
                    + " after remap, clearing action")
                stop(); ShellState.closeSystemDialog()
            }
        } }
    // Reentry guard (Dec 23 crash audit candidate 4): hide()
    // inside the sync loop can synchronously emit
    // activeChanged -> panelActiveChanged -> closePanel ->
    // onOpenPanelChanged, re-entering this loop while the
    // outer pass still iterates the wins map. A nested call
    // only marks pending; the outer pass re-runs once via
    // callLater against the then-current openPanel.
    property bool _panelSyncing: false
    property bool _panelSyncPending: false
    function syncPanels() {
        if (root._panelSyncing) {
            root._panelSyncPending = true; return }
        root._panelSyncing = true
        try {
            root._syncPanelsNow()
        } catch (e) {
            // F3: a JS error must never latch _panelSyncing
            // and kill every later toggle until restart.
            System.logShellEvent("panel sync error: " + e)
        } finally {
            root._panelSyncing = false
            if (root._panelSyncPending) {
                root._panelSyncPending = false
                Qt.callLater(function() { root.syncPanels() }) }
        }
    }
    function _syncPanelsNow() {
            System.logShellEvent("panel toggle openPanel=\""
                + ShellState.openPanel + "\"")
            // Imperative show/hide (Dec 23 gen663 VM proof):
            // toggle logged, menu highlight persisted, but
            // panel visible never flipped (no visible=true
            // log line) with persistent surfaces either --
            // the visible:open binding alone does not map
            // these layer-shell windows in the guest, while
            // Dock/MenuBar map via explicit show() in
            // main.cpp. So drive the surface imperatively
            // here, exactly like them; visible:open stays
            // as the declarative state for content/opacity.
            // Open-before-ready: incubate now (async, sliced);
            // ensurePanel's ready handler re-runs syncPanels
            // and shows it then. The toggle is never lost.
            if (ShellState.openPanel !== ""
                    && !root.panels[ShellState.openPanel]) {
                System.logShellEvent("panel "
                    + ShellState.openPanel
                    + " open queued, incubating")
                root.ensurePanel(ShellState.openPanel)
            }
            var wins = root.panels
            for (var id in wins) {
                var win = wins[id]
                if (ShellState.openPanel === id) {
                    win.show()
                    win.requestActivate()
                } else if (win.visible && id !== "search") {
                    win.hide()
                }
                if (ShellState.openPanel !== id)
                    root._panelRemapped[id] = false
                // Search hides itself after its reverse
                // close animation (SearchOverlay closeTimer);
                // hiding here cut it in one frame -- the
                // "no animation" Pratik flagged Dec 23.
                System.logShellEvent("panel " + id
                    + " after-toggle visible=" + win.visible
                    + " open=" + win.open + " size="
                    + win.width + "x" + win.height)
            }
    }
    // F4: Search hides via its own 190ms closeTimer; if that
    // is stopped/coalesced the surface stays mapped over the
    // next panel stealing clicks/keys. Root verifies.
    Timer { id: searchVerifyTimer; interval: 450
        onTriggered: {
            var sp = root.panels["search"]
            if (ShellState.openPanel !== "search"
                    && sp && sp.visible && !sp.open) {
                System.logShellEvent(
                    "search still mapped after close, hiding")
                sp.closing = false
                sp.hide()
            } } }
    Connections { target: ShellState
        function onOpenPanelChanged() {
            root.syncPanels()
            if (ShellState.openPanel !== "search"
                    && root.panels["search"]
                    && root.panels["search"].visible)
                searchVerifyTimer.restart()
        } }
    // First-run hello: once per installed user (marker in
    // state, written on finish only). Never while locked --
    // the lock owns the machine then; it appears after
    // unlock instead. Live session: welcomeDone() is true.
    Loader { id: welcomeLoader; asynchronous: true
        active: !ShellPrefs.welcomeDone() && !ShellState.locked
        source: "WelcomeHello.qml"
        onLoaded: {
            // F7: async load may finish after lock engaged or
            // welcome completed elsewhere; re-check before
            // presenting hello over/after the lock.
            if (ShellState.locked || ShellPrefs.welcomeDone()) {
                item.entered = false; return }
            SurfaceHost.configure(item); item.entered = true }
        onStatusChanged: {
            if (status === Loader.Error)
                System.logShellEvent(
                    "welcome hello load failed: " + source) } }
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
    Timer { interval: 1000; repeat: true
            running: ShellState.locked
        // Wall time, not tick count (F6): suspend/coalesced
        // timers must not stretch the dead-desktop window.
        // lockSurfacePresented now requires EVERY output.
        property real lockedSinceMs: 0
        onRunningChanged: if (!running) lockedSinceMs = 0
        onTriggered: {
            if (!ShellState.locked) { lockedSinceMs = 0; return }
            if (System.lockSurfacePresented()) {
                lockedSinceMs = 0; return }
            if (lockedSinceMs === 0) {
                lockedSinceMs = Date.now(); return }
            if (Date.now() - lockedSinceMs >= 8000) {
                System.logShellEvent(
                    "invisible lock: no lock surface presented"
                    + " in 8s, force-unlocking")
                lockedSinceMs = 0
                ShellState.forceUnlock()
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
    readonly property var _scrollBarModes:
        ["Automatic", "When scrolling", "Always"]
    readonly property var _scrollBarClicks:
        ["Jump to the next page",
         "Jump to the spot that's clicked"]
    function asBool(v, fallback) {
        if (v === undefined || v === null || v === "") return fallback
        if (v === true || v === 1) return true
        if (v === false || v === 0) return false
        var s = String(v).toLowerCase()
        if (s === "true" || s === "1" || s === "yes" || s === "on")
            return true
        if (s === "false" || s === "0" || s === "no" || s === "off")
            return false
        return fallback
    }
    function applyShared() {
        Theme.light = ShellPrefs.appearanceLight()
        if (root._qaEnabled
                && ShellPrefs.getString("qa/light", "") === "1")
            Theme.light = true
        var accent = String(ShellPrefs.sharedGet("appearance/accent", ""))
        // A corrupt/hand-edited accent assigned straight to the
        // color property becomes black shell-wide; only accept
        // a hex colour (what Settings writes).
        if (/^#(?:[0-9a-fA-F]{3}|[0-9a-fA-F]{4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$/.test(accent))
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
        // Software/VM graphics: panels map instantly via the
        // softwareGlass token, but Reduce Motion is the
        // user's accessibility choice ONLY. Coupling them
        // (4a4ce09) killed Dock magnification + all shell
        // animation on VMware (Pratik Dec 23 regression:
        // "Dock animation was working before").
        Theme.softwareGlass = ShellPrefs.softwareGlass()
        Theme.reduceMotionUser = asBool(
            ShellPrefs.sharedGet("a11y/reduceMotion", ""),
            ShellPrefs.getString("a11y/reduce-motion", "0") === "1")
        Theme.reduceMotion = Theme.reduceMotionUser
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
        var scrollBars = String(ShellPrefs.sharedGet(
            "customize/appearance-show-scroll-bars", "Automatic"))
        Theme.scrollBars =
            root._scrollBarModes.indexOf(scrollBars) >= 0
            ? scrollBars : "Automatic"
        var scrollClick = String(ShellPrefs.sharedGet(
            "customize/appearance-click-in-the-scroll-bar-to",
            "Jump to the next page"))
        Theme.scrollBarClick =
            root._scrollBarClicks.indexOf(scrollClick) >= 0
            ? scrollClick : "Jump to the next page"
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
    // F9: QA prefs are inert unless GLASS_QA=1 in the shell
    // environment (proof harness); a stray qa/* pref in a
    // normal session opens nothing, resizes nothing.
    readonly property bool _qaEnabled:
        typeof ShellPrefs.qaEnabled === "function"
        && ShellPrefs.qaEnabled()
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
            // F5 (batch997): already open -> apply live, never
            // leave a stale "emoji" for the next plain open.
            if (ShellState.searchOpen) {
                ShellState.pendingSearchText = "emoji"
                pendingSearchClearTimer.restart()
                if (root.panels["search"])
                    root.panels["search"]
                        .applyPendingSearchText()
                // Not ready yet: pendingSearchText stays set
                // and prepareOpen consumes it on first show.
            } else ShellState.openSearchWithText("emoji") } }
    Timer { id: pendingSearchClearTimer; interval: 5000
        onTriggered: ShellState.pendingSearchText = "" }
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
        if (System.lockRecoveryNeeded()) ShellState.recoverLock()
        if (root._qaEnabled
                && ShellPrefs.getString("qa/light", "") === "1")
            Theme.light = true
        var surface = root._qaEnabled
            ? ShellPrefs.getString("qa/surface", "") : ""
        // QA surface opens never punch through a recovered lock.
        if (ShellState.locked) surface = surface === "lock" ? surface : ""
        if (surface === "search") ShellState.showPanel("search")
        else if (surface === "launcher") ShellState.showPanel("launcher")
        else if (surface === "controlcentre") ShellState.showPanel("controlcentre")
        else if (surface === "notifications") ShellState.showPanel("notifications")
        else if (surface === "widgets") ShellState.showPanel("widgets")
        else if (surface === "accessibility")
            ShellState.showPanel("accessibility")
        else if (surface === "lock") ShellState.qaLock()
        else if (surface === "systemdialog-restart")
            ShellState.requestSystemDialog("restart")
        else if (surface === "systemdialog-shutdown")
            ShellState.requestSystemDialog("shutdown")
        else if (surface === "systemdialog-logout")
            ShellState.requestSystemDialog("logout")
        var menu = ShellState.locked || !root._qaEnabled ? ""
            : ShellPrefs.getString("qa/menu", "")
        // Anchor under the named title itself (openTitleById),
        // never a hardcoded x: qa/menu=menu:Go used to render
        // under Vision/Files. Titles refresh from FocusedApp,
        // so retry once on the next frame if not built yet.
        if (menu !== "") { menuBar.y = 40
            if (!menuBar.openTitleById(menu))
                Qt.callLater(function() { menuBar.openTitleById(menu) }) }
        var submenu = root._qaEnabled
            ? ShellPrefs.getString("qa/menu-submenu", "") : ""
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
        var pointer = root._qaEnabled && !ShellState.locked
            ? ShellPrefs.getString("qa/dock-pointer", "") : ""
        if (pointer !== "") {
            var pointerValue = parseFloat(pointer)
            if (isFinite(pointerValue)) dock.pointerX = pointerValue
        }
        // F10: startup earcon only once lock/welcome/QA
        // surface ownership is decided, and never under the
        // welcome hello or a recovered lock.
        if (!ShellState.locked && ShellPrefs.welcomeDone()
                && surface === "")
            System.playEarcon("startup")
    }
}
