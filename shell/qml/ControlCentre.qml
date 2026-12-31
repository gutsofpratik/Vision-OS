// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap, glass-ui bdc695f): on Qt 6.4 a Loader cannot instantiate
// ANY bound sourceComponent -- "Cannot instantiate bound
// component outside its creation context", item stays null.
// Unbound, Loader captures of id.* work and delegates'
// required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint
// calls unqualified without Bound, so silence only that check.
// qmllint disable unqualified
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Control Centre, frame-measured (v1 1:30 + v2 2:34 light /
// 3:06 dark, full-res crops): NO panel slab, pieces float on
// wallpaper, clear glass per appearance (batch4 Dec 20:
// dark = CLEAR charcoal-tinted + white ink, never the milky
// lavender that made dark identical to light; light clear =
// white whisper + dark ink; milky white ONLY light+Tinted).
// Grid ~292 wide: left pills 150x60 (Wi-Fi / Bluetooth
// only -- Pratik Dec 23: no AirDrop, no mirroring, no
// unavailable tiles, disc+name+Off), right Now Playing card
// 132x130 spanning rows 1-2, then Stage + Dark Mode (white
// disc when on) + Screenshot circles + Focus pill, Display
// + Sound slider cards 74 tall (label only, no status
// text), centred Edit Controls pill. Nothing else.
// Click a pill = toggle on/off at once (no press-and-
// press gesture anywhere in this panel, Pratik Dec 23).
// Hover reveals a chevron arrow at the pill's right edge;
// clicking the ARROW (never the pill body) opens ONLY the
// available list (Wi-Fi networks / Bluetooth devices) in a
// bordered card like the macOS Wi-Fi menu -- no off/on
// toggle or Settings footer inside (Pratik Dec 26: the
// toggle lives on the tile itself); Focus keeps its detail.
// Back/Esc returns. The arrow click must never toggle.
Window {
    id: win
    objectName: "controlcentre"; property bool open: ShellState.controlCentreOpen
    // Persistent surface (Dec 23 panel fix): configured by
    // main.cpp at startup like Dock/MenuBar, maps on open.
    // Loader-created panel windows never presented in VM
    // (gen648/659: state toggled, highlight persisted,
    // no surface) -- no Loader, no entered gate.
    // Gen745 paint-arch: Main.qml incubates panels after
    // the first core frame and flips surfaceReady only
    // after SurfaceHost.configure() -- visible:open must
    // never map an unconfigured layer surface.
    property bool surfaceReady: false
    visible: open && surfaceReady
    color: "transparent"
    flags: Qt.FramelessWindowHint
    // Video block is ~15.6% of screen width; 324 (picker 640).
    width: Math.min(win.view === "add" ? 640 : 339, win.screen ? Math.max(280, win.screen.width - 24) : 640) // batch892 F9 clamp
    // Window-geometry springs resize the layer surface
    // every frame (configure/commit churn on KWin's main
    // thread); on software/VM graphics geometry snaps and
    // only content opacity/scale animates (gen738 root).
    Behavior on width { enabled: !Theme.reduceMotion && !Theme.softwareGlass
        SpringAnimation { spring: Theme.springPanel
        damping: Theme.springDamping; epsilon: 0.25 } }
    // Height follows content (hidden tiles / detail views shrink the
    // panel, no dead slab): topMargin 40 + bottom margin 8 + column
    // margins 28. The hidden status line still counts in mainCol's
    // implicitHeight, so subtract it while empty.
    height: Math.min(win.view === "main" || win.view === "edit"
            ? 53 + mainCol.implicitHeight
              + (win.view === "edit" ? 140 : 0)
            : win.view === "add" ? 560
            : 53 + detailCol.implicitHeight,
            win.screen ? Math.max(320, win.screen.height - 60) : 9999) // batch892 F9 clamp
    Behavior on height { enabled: !Theme.reduceMotion && !Theme.softwareGlass
        SpringAnimation { spring: Theme.springPanel
        damping: Theme.springDamping; epsilon: 0.25 } }
    property string status: ""
    // CC material = Theme cc* tokens (single source, milky
    // rule): dark Clear is charcoal-tinted clear glass +
    // white ink (batch4: the old local white-whisper-both-
    // modes tokens made dark CC milky lavender, identical to
    // light -- Clear violation); light Clear white whisper +
    // dark ink; milky white ONLY light+Tinted, charcoal
    // firms ONLY dark+Tinted. Blur/refraction: in-scene
    // GlassBackdrop per pill (CcGlass) -- shell Canvas only,
    // no KWin effect dependency (panel rebuild Dec 22).
    readonly property bool ccSolid: Theme.reduceTransparency
                                    || Theme.increaseContrast
    readonly property bool ccMilky: Theme.light
                                    && Theme.tintT > 0.55
    readonly property bool ccDarkInk: Theme.light
    readonly property color ccInk: Theme.ccInk
    // Batch43: CC pills float on wallpaper (Clear veil is a
    // charcoal whisper, batch29) and the muted lines --
    // On/Off subtitles, artist, status, detail bodies -- sat
    // at white 0.72 with no halo, white-on-pale over the
    // lavender band in Dark (same class as NC batch38/41 +
    // Widgets batch42, same study wallpaper proof). NC
    // recipe: Dark muted ink white 0.88 (still under the
    // bold titles' full white; Increase Contrast / Light
    // keep Theme.ccMuted) + Text.Outline black 0.65 halo
    // on every CC ink/muted line (NC needed 0.8 at 11px on
    // a transparent plate; CC text is larger and sits on
    // the veil) + DemiBold muted lines in
    // Dark only. Light keeps dark ink + Raised white halo
    // + regular weight. No scrim/slab, Clear/Tinted and
    // the ccGlass veil untouched.
    readonly property color ccMuted: Theme.increaseContrast
        || Theme.light ? Theme.ccMuted : Qt.rgba(1, 1, 1, 0.88)
    readonly property int ccTextStyle: Theme.light
        ? Text.Raised : Text.Outline
    readonly property color ccHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.65)
    readonly property int ccMutedWeight: Theme.light
        ? Font.Normal : Font.DemiBold
    readonly property color ccGlass: Theme.ccGlass
    readonly property color ccGlassHover: Theme.ccGlassHover
    // Off disc grey / on disc blue (Theme tokens, Pratik
    // Dec 23); no local dark override greying the tile.
    readonly property color ccOffDisc: Theme.ccOffDisc
    readonly property color ccOnDisc: Theme.accent
    readonly property color ccOnInk: "white"
    readonly property color ccBorder: Theme.light
        ? Qt.rgba(0, 0, 0, 0.14) : Qt.rgba(1, 1, 1, 0.30)
    readonly property color ccSliderFill: Theme.ccSliderFill
    readonly property color ccSliderTrack: Theme.ccSliderTrack
    property string view: "main" // main | wifi | bluetooth | focus | display | sound | edit | add
    // Batch97: Display detail Night Shift state, re-read from
    // kwinrc [NightColor] on every pane change (the circle
    // hardcoded "Off" before, so Night Shift enabled in
    // Settings still read Off here; video f-0105 shows the
    // real On/Off under the circle).
    property bool nightShiftOn: false
    readonly property bool editing: win.view === "edit" || win.view === "add"
    // Batch757 (Testing754 F7): one cross-instance action
    // stamp -- the detail Capsule replaces the main one under
    // the same pointer, so a double-click on the arrow must
    // not toggle the radio on its second click, and a
    // double-click on the pill toggles once (macOS detail
    // transition absorbs the second click).
    property double lastCapsuleActionMs: 0
    function capsuleActionAllowed() {
        var now = Date.now()
        if (now - win.lastCapsuleActionMs < 400) return false
        win.lastCapsuleActionMs = now
        return true
    }
    // Batch757 (F4): Bluetooth subtitle names the connected
    // device like macOS, not a bare On. Binding-tracked.
    readonly property string bluetoothConnectedName: {
        var ds = System.bluetoothDevices
        for (var i = 0; i < ds.length; ++i)
            if (ds[i].connected)
                return ds[i].name !== "" ? ds[i].name
                                         : ds[i].address
        return ""
    }
    // Staggered content cascade on open / pane change (interruptible:
    // restarting mid-flight continues from the current value).
    property real cascade: 1
    property real detailCascade: 1
    // Stage values cached as arrays: stage(i) was called twice
    // per row (opacity + transform) on every cascade frame.
    // One array rebuild per cascade tick serves every row.
    readonly property var stages: {
        var out = []
        for (var i = 0; i < 6; ++i)
            out.push(Math.max(0, Math.min(1,
                (win.cascade - i * 0.08) / 0.6)))
        return out
    }
    readonly property var detailStages: {
        var out = []
        for (var i = 0; i < 8; ++i)
            out.push(Math.max(0, Math.min(1,
                (win.detailCascade - i * 0.1) / 0.6)))
        return out
    }
    NumberAnimation { id: cascadeAnim; target: win; property: "cascade"
        from: 0; to: 1; duration: Theme.cascadeMs; easing.type: Easing.OutQuint }
    NumberAnimation { id: detailCascadeAnim; target: win
        property: "detailCascade"; from: 0; to: 1
        duration: Theme.cascadeMs; easing.type: Easing.OutQuint }
    onViewChanged: {
        if (win.activeFocusItem && win.lastView === "main"
                && win.view !== "main" && win.view !== "edit")
            { var m = win.focusReturn; m[win.view] = win.activeFocusItem; win.focusReturn = m; win.originDetail = win.view }
        // Status belongs to the pane that raised it: a main-pane
        // note must not carry into a detail pane, nor a detail
        // error back to main (batch34 re-test PARTIAL). Clear
        // on EVERY view change -- arrow detail, back, Esc,
        // edit/add. Entering Wi-Fi/Bluetooth starts a fresh
        // scan so the device list is current (backend
        // coalesces; cache paints first).
        win.status = ""
        if (win.view === "wifi") System.scanWifi()
        else if (win.view === "bluetooth") System.scanBluetooth()
        if (win.open) openDataTimer.restart()
        win.announce(win.view === "main" ? "Control Centre"
            : win.view === "add" ? "Add Controls"
            : win.view === "edit" ? "Edit Controls"
            : win.view.charAt(0).toUpperCase() + win.view.slice(1))
        if (win.open) Qt.callLater(win.focusForView)
        if (win.open) {
        // Dec 27 gen734: cascade from 0 hid every row below
        // Wi-Fi/Bluetooth until it ran (and GUI-thread paint
        // jank stretched that) -- full CC must be present on
        // the first frame; panel opacity/scale is the entrance.
        if (win.view === "main" || win.view === "edit")
            { cascadeAnim.stop(); win.cascade = 1 }
        else detailCascadeAnim.restart() }
        // Batch662 F1: view switch hides sliders by ancestor;
        // drop their focus/dwell so arrows cannot step a hidden
        // instance and no dwell finishes with the pane gone.
        brightSlider.cancelInteraction()
        volSlider.cancelInteraction()
        detailSlider.cancelInteraction()
        win.lastView = win.view }
    // First-frame-first (gen745): nightShiftEnabled()
    // re-parses kwinrc and loadPrefs() re-reads the pref
    // store; both ran synchronously on the open/visible
    // path before CC's first frame could commit. Coalesce
    // them 34 ms past first paint (Launcher pattern);
    // last-known tiles paint instantly.
    Timer { id: openDataTimer; interval: 34
            onTriggered: if (win.open) {
                win.nightShiftOn
                    = System.nightShiftEnabled()
                win.loadPrefs() } }
    onOpenChanged: { if (win.open) openDataTimer.restart() }
    // Menu-bar Wi-Fi icon lands here on the Wi-Fi detail
    // (ShellState.pendingCcView): consume on open, and
    // immediately when already open.
    function applyPendingView() {
        if (ShellState.pendingCcView === "") return
        win.view = ShellState.pendingCcView
        ShellState.pendingCcView = ""
    }
    Connections { target: ShellState
        function onPendingCcViewChanged() {
            if (ShellState.pendingCcView === "") return
            if (win.open) win.applyPendingView() } }
    property bool showStage: true
    // Every control is removable in edit mode (video minus
    // badges) and re-addable from the Add Controls picker.
    property var shown: ({})
    function isShown(key) { return win.shown[key] !== false }
    function setShown(key, v) {
        win.setPref("show-" + key, v); win.loadPrefs() }
    // Batch802 (Testing batch799 F1/F2/F6): the one removal
    // route for minus badges. Gated on editing + a real key
    // (a badge keeping focus across Done/Esc, or a keyless
    // host, must never remove invisibly or write show-).
    // Announces through the status line (StaticText), hands
    // keyboard/AT focus to the next remaining badge (Done
    // when none) instead of orphaning it, and shields the
    // reflowed grid from a double-tap's second hit landing
    // on whatever slid under the pointer.
    property bool badgeShield: false
    Timer { id: removalShield; interval: 350
            onTriggered: win.badgeShield = false }
    function findBadge(item, key) {
        if (!item) return null
        if (item.objectName === "minusBadge-" + key) return item
        var kids = item.children || []
        for (var i = 0; i < kids.length; ++i) {
            var hit = win.findBadge(kids[i], key)
            if (hit) return hit }
        return null }
    function focusNextBadge(removedKey) {
        var start = 0
        for (var i = 0; i < win.catalogue.length; ++i)
            if (win.catalogue[i].key === removedKey) start = i + 1
        for (var j = 0; j < win.catalogue.length; ++j) {
            var k = win.catalogue[(start + j)
                                  % win.catalogue.length].key
            if (k === removedKey || !win.isShown(k)) continue
            var b = win.findBadge(mainCol, k)
            if (b) { b.forceActiveFocus(); return } }
        editBtn.forceActiveFocus() }
    function removeControl(key, name, viaPointer, moveFocus) {
        if (!win.editing || key === "") return
        if (viaPointer && win.badgeShield) return
        win.setShown(key, false)
        win.status = "Removed " + name
                     + " — Add Controls to restore"
        if (viaPointer) {
            win.badgeShield = true; removalShield.restart() }
        if (moveFocus && win.view === "edit")
            Qt.callLater(function() { win.focusNextBadge(key) }) }
    readonly property var catalogue: [
        { key: "wifi", label: "Wi-Fi", icon: "wifi", cat: "Connectivity" },
        { key: "bluetooth", label: "Bluetooth", icon: "bluetooth", cat: "Connectivity" },
        { key: "focus", label: "Focus", icon: "focus", cat: "Focus" },
        { key: "dark", label: "Dark Mode", icon: "appearance", cat: "Display & Brightness" },
        { key: "display", label: "Display", icon: "sun", cat: "Display & Brightness" },
        { key: "sound", label: "Sound", icon: "sound", cat: "Sound" },
        { key: "nowplaying", label: "Now Playing", icon: "music", cat: "Now Playing" },
        { key: "stage", label: "Stage", icon: "stage", macGlyph: "stage", cat: "Desktop" },
        { key: "screenshot", label: "Screenshot", icon: "screenshot", cat: "Utilities" } ]
    property string pickerCat: "All Controls"
    property string pickerQuery: ""

    // batch892 (Testing batch888 F1-F10): focus lifecycle,
    // spatial/type-ahead nav, plain-text external names,
    // live announcements, RTL mirroring. jo hai wahi kro:
    // no new controls/options, same macOS CC grammar.
    readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft
    property string announceText: ""
    property var focusReturn: ({})
    property string lastView: "main"
    property string originDetail: ""
    property string typeBuffer: ""
    function clean(v) { return String(v === undefined || v === null ? "" : v).replace(/[\u0000-\u001f\u007f\u200e\u200f\u202a-\u202e\u2066-\u2069]/g, "") }
    function announce(msg) { if (msg !== "") win.announceText = win.clean(msg) }
    onStatusChanged: win.announce(win.status)
    readonly property bool anyShown: { for (var i = 0; i < win.catalogue.length; ++i) if (win.isShown(win.catalogue[i].key)) return true; return false }
    readonly property var pickerResults: win.catalogue.filter(function(c) {
        return (win.pickerCat === "All Controls" || c.cat === win.pickerCat)
            && (win.pickerQuery === "" || c.label.toLowerCase().indexOf(win.pickerQuery) >= 0) })
    function resetPicker() { win.pickerQuery = ""; win.pickerCat = "All Controls"; if (pickerSearch) pickerSearch.text = "" }
    function focusItem(it) { if (it && it.visible && it.enabled !== false) { it.forceActiveFocus(); return true } return false }
    function focusForView() {
        if (!win.open || !Theme.keyboardNavigation) return
        if (win.view === "add") { win.focusItem(pickerSearch); return }
        if (win.view !== "main" && win.view !== "edit") { win.focusItem(backBtn); return }
        var back = win.focusReturn[win.originDetail]
        if (win.view === "main" && back && win.focusItem(back)) return
        if (win.focusItem(wifiTile) || win.focusItem(btTile)
                || win.focusItem(focusTile) || win.focusItem(editBtn)) return
        win.focusItem(emptyMainAdd)
    }
    function goBack() { win.view = "main" } // focus restored in onViewChanged via focusReturn
    function collectFocus(item, out) {
        if (!item) return out
        if (item.activeFocusOnTab && item.visible && item.enabled !== false && item.width > 0) out.push(item)
        var ch = item.children || []
        for (var i = 0; i < ch.length; ++i) win.collectFocus(ch[i], out)
        return out
    }
    function moveFocusSpatial(dx, dy) {
        var pane = win.view === "add" ? pickerPane
            : (win.view === "main" || win.view === "edit") ? mainPane : detailPane
        var items = win.collectFocus(pane, [])
        var cur = win.activeFocusItem
        if (!cur || items.indexOf(cur) < 0) { win.focusForView(); return true }
        var cp = cur.mapToItem(viewport, cur.width / 2, cur.height / 2)
        var best = null, bestScore = 1e18
        for (var i = 0; i < items.length; ++i) {
            var it = items[i]; if (it === cur) continue
            var pp = it.mapToItem(viewport, it.width / 2, it.height / 2)
            var vx = pp.x - cp.x, vy = pp.y - cp.y
            if (dx !== 0 && vx * dx <= 4) continue
            if (dy !== 0 && vy * dy <= 4) continue
            var score = Math.abs(dx !== 0 ? vx : vy) + Math.abs(dx !== 0 ? vy : vx) * 3
            if (score < bestScore) { bestScore = score; best = it }
        }
        if (best) best.forceActiveFocus()
        return true
    }
    function typeAhead(ch) {
        win.typeBuffer = (win.typeBuffer + ch.toLowerCase()).slice(-12)
        var pane = win.view === "add" ? pickerPane
            : (win.view === "main" || win.view === "edit") ? mainPane : detailPane
        var items = win.collectFocus(pane, [])
        for (var i = 0; i < items.length; ++i) {
            var nm = ""
            try { nm = items[i].Accessible.name || "" } catch (e) {}
            if (String(nm).toLowerCase().indexOf(win.typeBuffer) === 0) {
                items[i].forceActiveFocus(); return true }
        }
        win.typeBuffer = ch.toLowerCase(); return false
    }
    function duplicateSuffix(list, idx, key) {
        var name = list[idx] ? list[idx][key] : "", count = 0, occ = 0
        for (var i = 0; i < list.length; ++i) if (list[i][key] === name) { count++; if (i <= idx) occ++ }
        return count > 1 ? " \u00b7 #" + occ + " of " + count : ""
    }
    function ensureDeviceVisible(row) {
        if (!row || !deviceFlick) return
        var y = row.mapToItem(deviceCol, 0, 0).y
        if (y < deviceFlick.contentY) deviceFlick.contentY = y
        else if (y + row.height > deviceFlick.contentY + deviceFlick.height)
            deviceFlick.contentY = y + row.height - deviceFlick.height
    }
    function scrollDevices(frac) {
        if (!deviceFlick) return
        var maxY = Math.max(0, deviceFlick.contentHeight - deviceFlick.height)
        deviceFlick.contentY = frac < 0 ? 0 : frac > 1 ? maxY
            : Math.max(0, Math.min(maxY, deviceFlick.contentY + frac * deviceFlick.height))
    }
    function pref(key, fallback) {
        return ShellPrefs.getString("cc/" + key, fallback ? "1" : "0") === "1"
    }
    function setPref(key, v) { ShellPrefs.setString("cc/" + key, v ? "1" : "0") }
    // Settings > Desktop & Dock > Stage (shared customize/*):
    // the circle below toggles the desktop Stage strip for real
    // (Wallpaper.qml renders it); re-read on open + watcher.
    property bool stageOn: false
    function loadPrefs() {
        var m = {}
        for (var i = 0; i < win.catalogue.length; ++i)
            m[win.catalogue[i].key] =
                win.pref("show-" + win.catalogue[i].key, true)
        win.shown = m
        win.showStage = m.stage
        var st = ShellPrefs.sharedGet(
            "customize/desktop-dock-stage-manager", "")
        win.stageOn = st === true || st === "true" || st === 1
                      || st === "1"
    }
    // Closed panel: loadPrefs on show (onVisibleChanged)
    // covers it; don't re-read prefs for invisible tiles on
    // every shared-store change.
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() {
                      if (win.open) win.loadPrefs() } }
    // Async setters (System.setterFailed): the click already
    // returned "accepted", so a real backend failure lands
    // here -- status in the owning pane + slider revert,
    // never a silent optimistic lie.
    Connections { target: System
        function onSetterFailed(kind) {
            if (!win.open) return
            if (kind === "brightness") {
                if (win.view === "main" || win.view === "display")
                    win.status = "Brightness couldn't change"
                brightSlider.revertToBackend()
                // Batch662 F3: the detail instance too -- it
                // was the one being dragged, the hidden main
                // slider reverting left its knob lying.
                if (win.view === "display")
                    detailSlider.revertToBackend()
            } else if (kind === "volume") {
                if (win.view === "main" || win.view === "sound")
                    win.status = "Volume couldn't change"
                volSlider.revertToBackend()
                if (win.view === "sound")
                    detailSlider.revertToBackend()
            } else if (kind === "wifi") {
                if (win.view === "main" || win.view === "wifi")
                    win.status = "Wi-Fi couldn't change"
            } else if (kind === "bluetooth") {
                if (win.view === "main" || win.view === "bluetooth")
                    win.status = "Bluetooth couldn't change"
            } else if (kind === "network") {
                if (win.view === "wifi")
                    win.status = "Couldn't join that network"
            } else if (kind === "devices") {
                if (win.view === "bluetooth")
                    win.status = "Couldn't connect to that device"
            } } }
    // Batch662 F3: source = the slider instance that moved
    // (main or detail); failure reverts that one, not always
    // the hidden main instance.
    Timer { id: brightTimer; interval: Theme.sliderApplyMs; property int pending: 0
            property var source: null
            onTriggered: { var okB = System.setBrightness(pending)
                // Deferred commit may land after a view change;
                // only surface it in a pane that owns brightness
                // (main/display), never stale in another detail.
                if (win.view === "main" || win.view === "display")
                    win.status = okB ? "" : "Brightness couldn't change"
                // Failed commit: knob returns to the real backend
                // value instead of staying at the optimistic drag
                // position with only a toast (batch3 P2).
                if (!okB) (brightTimer.source
                    ? brightTimer.source : brightSlider)
                    .revertToBackend() } }
    Timer { id: volTimer; interval: Theme.sliderApplyMs; property int pending: 0
            property var source: null
            onTriggered: {
                var ok = System.setVolume(pending)
                if (win.view === "main" || win.view === "sound")
                    win.status = ok ? "" : "Volume couldn't change"
                // NO earcon here (Pratik Dec 26): this timer
                // fires every sliderApplyMs through a drag, so
                // pinging here stacked dozens of overlapping
                // tones = continuous sound. One ping only, on
                // release (both sliders below).
                if (!ok) (volTimer.source ? volTimer.source
                    : volSlider).revertToBackend() } }
    function openSettings(pane) {
        ShellState.closeOverlays()
        Apps.launchExec("glass-settings --pane=" + pane)
    }

    // Glyph kinds GlassIcon carries under Vision names
    // (stage/music/transport): thin wrapper keeping the
    // kind/tint API; rendering is MacTahoe symbolic via GlassUI.GlassIcon.
    component Glyph: GlassUI.GlassIcon {
        id: glyphItem
        property string kind: "music"
        property color tint: win.ccInk
        name: glyphItem.kind
        color: glyphItem.tint
        width: 24; height: 24
    }

    // CC glass finish (milky rule, Pratik Dec 19): pills
    // float on wallpaper over the mode veil -- light clear /
    // light-tinted milky in Light, dark translucent / dark
    // tint in Dark (win.ccGlass). The finish follows the
    // veil: white sheen/specular arcs are edge light in both
    // modes, but the inner rim + bottom shade flip ink in
    // Light (a white rim on milky/light-clear glass vanished,
    // and the old dark-calibrated 0.17 bottom shade read as
    // a grey band). Top sheen falling to a bottom shade, 1px
    // inner rim, specular top arc fading before the corners,
    // bottom shade line -- light from above, never a closed
    // bright ring. Flat under Reduce Transparency.
    // Batch1122 (Testing1119 F1-F10, rebased on the Dec 26
    // fake-rim removal: no painted sheen/arc returns):
    // hover steps the veil HERE (host colour sits under the
    // opaque backdrop, so host-side hover was buried on
    // default-veil pills); solid gate is RT||IC
    // (win.ccSolid), flat like RT; dim fades the veil only,
    // backdrop stays opaque; finish insets 1px inside the
    // host border so the hairline (Light bottom definition)
    // and keyboard focus ring read continuous; radius
    // clamped inside the curve at any size; veil
    // cross-fades with host colours on appearance flips;
    // overGlass composites the pill veil beneath (badge /
    // disc overlap is double glass, not a wallpaper hole).
    component CcGlass: Item {
        id: ccg
        property int radius: 21
        property real strength: 1.0
        // Veil counted once OVER the blurred backdrop: the
        // pill Rectangle's own colour sits under the opaque
        // backdrop canvas, so the same veil repaints here --
        // net one veil, stripes softened+bent inside the pill
        // (batch4 P0: sharp hatch through every CC pill).
        // backdrop:false for opaque fills (blue on-discs).
        property color veil: win.ccGlass
        property bool backdrop: true
        property bool hovered: false
        property real dim: 1.0
        property bool overGlass: false
        readonly property real effStrength:
            Math.max(0, Math.min(1, ccg.strength))
        readonly property real effDim:
            Math.max(0, Math.min(1, ccg.dim))
        readonly property real r: Math.max(0,
            Math.min(ccg.radius, width / 2, height / 2))
        readonly property color baseVeil: ccg.hovered
            ? win.ccGlassHover : ccg.veil
        // Over another pill the sampled wallpaper lacks the
        // pill veil beneath: composite it (double veil) so
        // the overlap keeps the underlying tint.
        readonly property color effVeil: {
            var base = ccg.baseVeil
            var a = ccg.overGlass
                ? 1 - (1 - base.a) * (1 - win.ccGlass.a)
                : base.a
            return Qt.rgba(base.r, base.g, base.b,
                           a * ccg.effDim)
        }
        GlassBackdrop { anchors.fill: parent
            anchors.margins: 1
            visible: ccg.backdrop && !win.ccSolid
            surface: "controlcentre"; anchorKind: "top-right"
            radius: Math.max(0, ccg.r - 1)
            blurSigma: Theme.ccBlurSigma
                * (ccg.overGlass ? 1.4 : 1.0)
                * (0.7 + 0.3 * ccg.effStrength)
            bezel: Theme.ccBezel
            rimShift: Theme.ccRimShift
            rimExponent: Theme.ccRimCurve
            rimSharp: Theme.ccRimSharp; smoothBlur: true
            saturation: Theme.ccSaturation }
        Rectangle { anchors.fill: parent
            anchors.margins: 1
            radius: Math.max(0, ccg.r - 1)
            visible: ccg.backdrop && !win.ccSolid
            color: ccg.effVeil
            Behavior on color { ColorAnimation {
                duration: Theme.fadeMs } } }
        // Dec 26: no painted sheen/specular arc (fake rim);
        // pill = backdrop displacement + veil + hairline.
    }

    // CC pieces float on wallpaper with NO shadow (Pratik
    // Dec 24, f-0057: pills/tiles/sliders shadowless, rim +
    // refraction only). Component kept as an empty shell so
    // every CcPieceShadow call site stays valid and layout
    // slack is unchanged; it instantiates nothing.
    component CcPieceShadow: Item {
        property real hostHeight: 60
        property real hostRadius: 30
        z: -1; clip: true
        anchors.left: parent.left; anchors.right: parent.right
        anchors.top: parent.bottom
        height: Theme.pieceShadowOffsetY + 4
    }

    // Mac-correct glyphs the vendored MacTahoe subset cannot
    // supply: "sidebar" is a chevron in a box (not Stage
    // Manager). Drawn here at Tahoe weight instead: Stage =
    // thumbnail strip + main window; transport triangles;
    // Dark Mode half disc. Canvas, repainted on tint / fill
    // / size change.
    component MacGlyph: Canvas {
        id: mg
        property string kind: "stage"
        property color tint: win.ccInk
        property color fill: "transparent"
        // Batch62: opt-in legibility halo for glyphs floating
        // directly on card glass (Now Playing transport washed
        // pale Dark over lavender, same-wallpaper harness).
        // Disc-seated glyphs leave it transparent.
        property color haloColor: "transparent"
        // Batch752 F10: RTL mirror (stage strip / dark-mode
        // half-disc flip with layout direction).
        property bool mirror: false
        scale: mirror ? -1 : 1
        transformOrigin: Item.Center
        width: 24; height: 24
        antialiasing: true
        onKindChanged: requestPaint()
        onTintChanged: requestPaint()
        onHaloColorChanged: requestPaint()
        onFillChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            var ctx = getContext("2d"); ctx.reset()
            var w = width, h = height
            var lw = Math.max(2.2, w * 0.105)
            if (mg.haloColor.a > 0.01) {
                ctx.shadowColor = mg.haloColor
                ctx.shadowBlur = 3
                ctx.shadowOffsetX = 0; ctx.shadowOffsetY = 0 }
            ctx.strokeStyle = mg.tint; ctx.fillStyle = mg.tint
            ctx.lineWidth = lw; ctx.lineCap = "round"
            function rr(x, y, rw, rh, r) {
                ctx.beginPath()
                ctx.moveTo(x + r, y)
                ctx.arcTo(x + rw, y, x + rw, y + rh, r)
                ctx.arcTo(x + rw, y + rh, x, y + rh, r)
                ctx.arcTo(x, y + rh, x, y, r)
                ctx.arcTo(x, y, x + rw, y, r)
                ctx.closePath() }
            function arcs(cx, cy, radii, span) {
                for (var i = 0; i < radii.length; ++i) {
                    ctx.beginPath()
                    ctx.arc(cx, cy, radii[i],
                            -Math.PI / 2 - span, -Math.PI / 2 + span)
                    ctx.stroke() } }
            if (mg.kind === "stage") {
                // Filled glyph (video): three thumbnail slabs
                // + filled main window, never dotted-thin.
                for (var d = 0; d < 3; ++d) {
                    rr(w * 0.04, h * (0.10 + d * 0.30),
                       w * 0.20, h * 0.20, 3); ctx.fill() }
                rr(w * 0.34, h * 0.10, w * 0.62, h * 0.80, 5)
                ctx.fill()
            } else if (mg.kind === "darkmode") {
                // Half-filled circle (video Dark glyph): ring +
                // filled left half, ink follows the disc.
                ctx.lineWidth = Math.max(1.8, w * 0.09)
                ctx.beginPath()
                ctx.arc(w / 2, h / 2, w * 0.40, 0, Math.PI * 2)
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(w / 2, h / 2, w * 0.40,
                        Math.PI / 2, Math.PI * 1.5)
                ctx.closePath(); ctx.fill()
            } else if (mg.kind === "play" || mg.kind === "pause"
                       || mg.kind === "prev" || mg.kind === "next") {
                // Filled transport (video), never outline icons.
                function tri(x0, dir) {
                    ctx.beginPath()
                    ctx.moveTo(x0, h * 0.14)
                    ctx.lineTo(x0 + dir * w * 0.62, h * 0.50)
                    ctx.lineTo(x0, h * 0.86)
                    ctx.closePath(); ctx.fill() }
                if (mg.kind === "play") tri(w * 0.24, 1)
                else if (mg.kind === "pause") {
                    ctx.fillRect(w * 0.22, h * 0.14, w * 0.20, h * 0.72)
                    ctx.fillRect(w * 0.58, h * 0.14, w * 0.20, h * 0.72) }
                else if (mg.kind === "prev") {
                    ctx.fillRect(w * 0.08, h * 0.16, w * 0.13, h * 0.68)
                    tri(w * 0.86, -1) }
                else {
                    tri(w * 0.14, 1)
                    ctx.fillRect(w * 0.79, h * 0.16, w * 0.13, h * 0.68) }
            }
        }
    }

    // Edit-mode minus badge overlapping a control's top-left
    // corner (video 01:59); tap removes that control.
    component MinusBadge: Rectangle {
        id: minusBadge
        property string editKey: ""
        property string editName: ""
        objectName: "minusBadge-" + minusBadge.editKey
        // Batch802 F1/F8: one live gate for keys/AT/mouse/tab.
        readonly property bool live: win.editing
            && minusBadge.editKey !== ""
        property bool spaceArmed: false
        // Batch109: badges popped in/out in one frame on
        // Edit/Done while the panel height springs and rows
        // cascade (video 01:59 edit mode grows in). Same
        // popIn/popOut fade+scale as the menus; settled
        // edit/main states identical, clicks/tab gated to
        // editing so the exit fade is inert scenery.
        visible: opacity > 0.01
        opacity: minusBadge.live ? 1 : 0
        // Batch802 F4: pressed step on the destructive disc
        // (RM-gated by the Behavior below), pop scale kept.
        scale: !minusBadge.live ? 0.6
               : badgeArea.pressed ? Theme.pressScaleIcon : 1
        transformOrigin: Item.Center
        Behavior on opacity { NumberAnimation {
            duration: win.editing ? Theme.popInMs
                                  : Theme.popOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation { duration: win.editing
                              ? Theme.popInMs : Theme.popOutMs
                              easing.type: Easing.OutQuint } }
        z: 5; width: 21; height: 21; radius: 11
        x: LayoutMirroring.enabled
            ? parent.width - width + 6 : -6
        y: -6
        // Batch802 F4: hover veil step like every CC piece.
        color: badgeArea.containsMouse && minusBadge.live
               ? win.ccGlassHover : win.ccGlass
        Behavior on color { ColorAnimation {
            duration: Theme.fadeMs } }
        border.color: activeFocus ? Theme.focusRing : win.ccBorder
        // Batch802 F7: real focus step (was 1:1 dead code);
        // Increase Contrast firms it further.
        border.width: minusBadge.activeFocus
                      ? (Theme.increaseContrast ? 2 : 1) : 1
        activeFocusOnTab: Theme.keyboardNavigation && minusBadge.live
        Accessible.ignored: !minusBadge.live
        Accessible.role: Accessible.Button
        Accessible.name: "Remove " + minusBadge.editName
        Accessible.description: "Removes " + minusBadge.editName
                                + " from Control Centre"
        Accessible.onPressAction: win.removeControl(
            minusBadge.editKey, minusBadge.editName, false, true)
        // Batch802 F8: Space arms on press, activates on
        // release (mac button grammar), Esc/drag-off cancels,
        // auto-repeat never re-fires. Return/Enter act on
        // press, repeat ignored. All gated on live (F1).
        Keys.onSpacePressed: event => {
            if (!event.isAutoRepeat && minusBadge.live)
                minusBadge.spaceArmed = true }
        Keys.onReleased: event => {
            if (event.key !== Qt.Key_Space) return
            var was = minusBadge.spaceArmed
            minusBadge.spaceArmed = false
            if (was && minusBadge.live)
                win.removeControl(minusBadge.editKey,
                                  minusBadge.editName, false, true) }
        Keys.onEscapePressed: event => {
            if (minusBadge.spaceArmed) {
                minusBadge.spaceArmed = false
                event.accepted = true }
            else event.accepted = false }
        Keys.onReturnPressed: event => {
            if (!event.isAutoRepeat && minusBadge.live)
                win.removeControl(minusBadge.editKey,
                                  minusBadge.editName, false, true) }
        Keys.onEnterPressed: event => {
            if (!event.isAutoRepeat && minusBadge.live)
                win.removeControl(minusBadge.editKey,
                                  minusBadge.editName, false, true) }
        onActiveFocusChanged: if (!activeFocus)
                                  minusBadge.spaceArmed = false
        // Batch802 F1: leaving edit drops badge focus, so
        // Space in the main view can never remove invisibly.
        Connections { target: win
            function onEditingChanged() {
                if (!win.editing) {
                    minusBadge.spaceArmed = false
                    minusBadge.focus = false } } }
        // Batch802 F7: outer focus ring (transport grammar)
        // so focus reads on clear glass over pale wallpaper.
        Rectangle { anchors.fill: parent; anchors.margins: -3
            radius: 14; color: "transparent"
            visible: minusBadge.activeFocus
            border.color: Theme.focusRing
            border.width: Theme.increaseContrast ? 2
                          : Theme.focusBorderWidth }
        CcGlass { anchors.fill: parent; radius: 11; strength: 0.7
                  veil: minusBadge.color; overGlass: true }
        // Batch60: badge floats half off the pill over raw
        // wallpaper; unhaloed white minus washed invisible
        // Dark over mint/lavender (same-wallpaper harness,
        // video f-1604 badges stay defined). Batch43 halo.
        // Batch802 F7: glyph ignored by AT (no duplicate
        // unnamed node beside "Remove X").
        GlassUI.GlassIcon { anchors.centerIn: parent; name: "minus"
            width: 12; height: 12; color: win.ccInk
            haloColor: win.ccHalo; Accessible.ignored: true }
        // Batch802 F5: right/middle/wheel swallowed in edit
        // (never fall through to click-away and close the
        // panel mid-edit; no invented context menu).
        MouseArea { id: badgeArea; anchors.fill: parent
            anchors.margins: -6
            enabled: minusBadge.live
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            acceptedButtons: Qt.LeftButton
                             | Qt.RightButton | Qt.MiddleButton
            onWheel: event => { event.accepted = true }
            onClicked: mouse => {
                if (mouse.button === Qt.LeftButton)
                    win.removeControl(minusBadge.editKey,
                                      minusBadge.editName, true,
                                      minusBadge.activeFocus) } }
    }

    // Glyph-only glass circle (stage / quick controls).
    // ON = blue filled + white glyph; OFF = grey disc
    // (ccOffDisc, Pratik Dec 23) + ink glyph. Plain click
    // only -- no press-and-press gesture. Batch752
    // (testing batch749 F1-F10): one live gate
    // (!editing && available && enabled && presented)
    // drives mouse/Keys/AT/dwell/focus, so edit mode,
    // unavailable circles and cascade-invisible circles
    // are inert on every input path, not just the mouse.
    component CircleBtn: Rectangle {
        id: circ
        property string icon: ""        // GlassIcon name, or…
        property string glyph: ""       // …original Glyph kind
        property string macGlyph: ""    // …or MacGlyph kind
        property bool on: false
        property bool available: true
        property bool checkable: true
        property string name: ""
        property string description: ""
        property string editKey: ""
        // F5: false while the open/detail cascade still has
        // this circle transparent/offset; inert until settled.
        property bool presented: true
        readonly property bool live: !win.editing
            && circ.available && circ.enabled && circ.presented
        signal clicked()
        width: 60; height: 60; radius: width / 2
        // Hover is one veil step up on the same disc, never
        // a white/dark inversion that reads as a state
        // change; CcGlass stays mounted so Clear refraction
        // never pops off under the pointer (F6/F7).
        readonly property color offDisc: !circ.available
                || !circ.enabled
            ? win.ccGlass
            : circArea.hoverInside && circ.live
            ? Qt.rgba(win.ccOffDisc.r, win.ccOffDisc.g,
                      win.ccOffDisc.b,
                      Math.min(1, win.ccOffDisc.a + 0.12))
            : win.ccOffDisc
        color: circ.on && circ.available ? Theme.accent
                                         : circ.offDisc
        border.color: win.ccBorder
        border.width: 1
        // Off never greys the circle (Pratik Dec 23); an
        // unavailable circle loses the grey disc instead
        // (clear glass, F2) -- glyph stays full strength.
        opacity: 1.0
        readonly property bool pressedVisual: circArea.pressed
            && circArea.containsMouse && circArea.hoverInside
        scale: circ.pressedVisual ? Theme.pressScale : 1.0
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springSnap
            damping: Theme.springDamping; epsilon: 0.002 } }
        Behavior on color { ColorAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
        Accessible.role: circ.checkable ? Accessible.CheckBox
                                        : Accessible.Button
        Accessible.name: circ.name
        Accessible.description: circ.description
        Accessible.checked: circ.checkable
            ? circ.on && circ.available : false
        Accessible.checkable: circ.checkable
        // No Accessible.disabled in QtQuick: the disabled
        // state derives from Item.enabled (assigning it
        // failed the whole shell load, Dec 26).
        Accessible.focusable: circ.live
        Accessible.ignored: !circ.presented
        Accessible.onPressAction: if (circ.live) circ.clicked()
        activeFocusOnTab: Theme.keyboardNavigation && circ.live
        property bool spaceArmed: false
        onLiveChanged: if (!circ.live) {
            circ.spaceArmed = false; circ.dwellCancel() }
        Keys.onPressed: event => {
            if (event.isAutoRepeat
                    || (event.modifiers
                        & (Qt.ControlModifier | Qt.MetaModifier
                           | Qt.AltModifier)))
                return
            if (event.key === Qt.Key_Escape) {
                // Esc cancels an armed Space/dwell only;
                // otherwise it must reach the window Escape
                // shortcut (back/close) -- accepting it here
                // unconditionally made Esc dead whenever a
                // circle held focus (Stage/Dark/Screenshot).
                var wasArmed = circ.spaceArmed
                circ.spaceArmed = false; circ.dwellCancel()
                event.accepted = wasArmed
            } else if (event.key === Qt.Key_Left
                       || event.key === Qt.Key_Right) {
                var fwd = (event.key === Qt.Key_Right)
                    !== LayoutMirroring.enabled
                var nxt = circ.nextItemInFocusChain(fwd)
                if (nxt) nxt.forceActiveFocus()
                event.accepted = true
            } else if (!circ.live) {
                return
            } else if (event.key === Qt.Key_Space) {
                circ.spaceArmed = true; circ.dwellCancel()
                event.accepted = true
            } else if (event.key === Qt.Key_Return
                       || event.key === Qt.Key_Enter) {
                circ.dwellCancel(); circ.clicked()
                event.accepted = true
            }
        }
        Keys.onReleased: event => {
            if (event.key === Qt.Key_Space && circ.spaceArmed) {
                circ.spaceArmed = false
                if (circ.live && !event.isAutoRepeat)
                    circ.clicked()
                event.accepted = true
            }
        }
        // Dwell control (Theme, live): resting 1.2 s clicks
        // through the same clicked() as tap/Space/AT press.
        // Cancelled by press/Keys/wheel/live-gate loss; a
        // dwell click suppresses the release click of a
        // press-hold (F4), and after a stillness beat the
        // circle can dwell again on movement, no exit needed.
        property real dwellProgress: 0
        property bool dwellDone: false
        property bool dwellSuppressClick: false
        property real dwellX: 0
        property real dwellY: 0
        NumberAnimation { id: circDwellAnim; target: circ
            property: "dwellProgress"; from: 0; to: 1
            duration: Theme.dwellMs
            onFinished: {
                circ.dwellDone = true
                if (Theme.dwellControl && circ.live
                        && ShellState.controlCentreOpen) {
                    circ.dwellSuppressClick = true
                    circ.clicked()
                    circDwellReset.restart()
                }
            } }
        Timer { id: circDwellReset; interval: 600
            onTriggered: {
                circ.dwellDone = false
                if (!circArea.pressed)
                    circ.dwellSuppressClick = false
            } }
        function dwellStart(x, y) {
            circ.dwellX = x; circ.dwellY = y
            if (Theme.dwellControl && circ.live
                    && !circ.dwellDone)
                circDwellAnim.restart()
        }
        function dwellCancel() {
            circDwellAnim.stop(); circ.dwellProgress = 0
            circ.dwellDone = false
        }
        property color glyphColor: circ.on && circ.available
            ? "white" : win.ccInk
        // Batch63 halo: off-disc glyphs sit on translucent
        // glass, not a saturated fill; blue ON disc carries
        // its own contrast.
        readonly property color glyphHalo:
            circ.on && circ.available ? "transparent"
                                      : win.ccHalo
        // Glass finish over the disc; backdrop blur/refraction
        // for the off disc, sheen only over blue ON. Always
        // mounted -- hover steps the veil, never unmounts (F6).
        CcGlass { anchors.fill: parent; radius: circ.radius
            veil: circ.color
            backdrop: !(circ.on && circ.available)
            strength: circ.on && circ.available ? 0.65 : 1.0 }
        Item { anchors.fill: parent
            scale: circ.on && circ.available ? 1.0 : 0.94
            Behavior on scale { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.002 } }
            GlassUI.GlassIcon { visible: circ.icon !== ""
                name: circ.icon
                weight: circ.on && circ.available
                    ? "fill" : "bold"
                anchors.centerIn: parent
                width: circ.width * 0.52
                height: circ.height * 0.52
                color: circ.glyphColor
                haloColor: circ.glyphHalo }
            Glyph { visible: circ.glyph !== ""; kind: circ.glyph
                anchors.centerIn: parent
                width: circ.width * 0.50
                height: circ.height * 0.50
                tint: circ.glyphColor
                haloColor: circ.glyphHalo }
            MacGlyph { visible: circ.macGlyph !== ""
                kind: circ.macGlyph
                mirror: LayoutMirroring.enabled
                anchors.centerIn: parent
                width: circ.width * 0.58
                height: circ.height * 0.58
                tint: circ.glyphColor; fill: circ.color
                haloColor: circ.glyphHalo } }
        // Dwell pause bar along the circle's lower chord.
        Rectangle { height: 2; radius: 1
            color: circ.on && circ.available
                ? "white" : Theme.accent
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 9
            width: 34 * circ.dwellProgress
            visible: circ.dwellProgress > 0 && !circ.dwellDone }
        // F3: focus ring topmost above CcGlass, 2px, so Tab
        // focus reads Dark+Light+Tinted+Clear (the old root
        // border was painted under the backdrop canvas).
        Rectangle { id: circFocusRing; z: 4
            anchors.fill: parent; anchors.margins: 1
            radius: circ.radius - 1; color: "transparent"
            border.color: Theme.focusRing; border.width: 2
            visible: circ.activeFocus || circ.spaceArmed }
        // F8: glyph-only circles teach their name on hover.
        Rectangle { id: circTip; z: 6
            visible: opacity > 0.01
            opacity: circTipTimer.fired && circArea.hoverInside
                && circ.live && circ.name !== "" ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.reduceMotion ? 0 : 90 } }
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.bottom; anchors.topMargin: 6
            width: circTipText.implicitWidth + 16; height: 22
            radius: 6; color: win.ccGlass
            border.color: win.ccBorder; border.width: 1
            Text { id: circTipText; anchors.centerIn: parent
                textFormat: Text.PlainText
                text: circ.name; color: win.ccInk
                font.family: Theme.font
                font.pixelSize: Theme.subhead } }
        Timer { id: circTipTimer; interval: 600
            property bool fired: false
            onTriggered: fired = true }
        MinusBadge { editKey: circ.editKey
            editName: circ.name }
        MouseArea { id: circArea; anchors.fill: parent
            enabled: circ.live
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton
                | Qt.RightButton | Qt.MiddleButton
            cursorShape: circ.live && hoverInside
                ? Qt.PointingHandCursor : Qt.ArrowCursor
            // F8: circular hit area -- corners outside the
            // disc are dead and fall through to the gaps;
            // right/middle inside are swallowed, never
            // reaching whatever is behind.
            property bool hoverInside: false
            function insideCircle(x, y) {
                var dx = x - circ.width / 2
                var dy = y - circ.height / 2
                var r = circ.width / 2
                return dx * dx + dy * dy <= r * r
            }
            onEntered: {
                hoverInside = insideCircle(mouseX, mouseY)
                if (hoverInside) {
                    circ.dwellStart(mouseX, mouseY)
                    circTipTimer.restart() } }
            onExited: {
                hoverInside = false
                circTipTimer.stop(); circTipTimer.fired = false
                circ.dwellCancel()
                circ.dwellSuppressClick = false }
            onPositionChanged: mouse => {
                var was = hoverInside
                hoverInside = insideCircle(mouse.x, mouse.y)
                if (!hoverInside) {
                    circ.dwellCancel()
                    circTipTimer.stop()
                    circTipTimer.fired = false
                } else if (!was) {
                    circ.dwellStart(mouse.x, mouse.y)
                    circTipTimer.restart()
                } else if (Math.abs(mouse.x - circ.dwellX) > 8
                        || Math.abs(mouse.y - circ.dwellY) > 8)
                    circ.dwellStart(mouse.x, mouse.y) }
            onPressed: mouse => {
                if (!insideCircle(mouse.x, mouse.y)) {
                    mouse.accepted = false; return }
                circ.dwellCancel() }
            onWheel: wheel => {
                if (!insideCircle(wheel.x, wheel.y)) {
                    wheel.accepted = false; return }
                circ.dwellCancel(); wheel.accepted = true }
            onClicked: mouse => {
                if (mouse.button !== Qt.LeftButton
                        || !insideCircle(mouse.x, mouse.y))
                    return
                if (circ.dwellSuppressClick) {
                    circ.dwellSuppressClick = false; return }
                if (Theme.keyboardNavigation)
                    circ.forceActiveFocus()
                circ.clicked() } }
    }

    // Labelled capsule (Wi-Fi / Bluetooth / Focus / detail
    // rows): glass pill, filled circle left, bold name +
    // muted status. Click the pill = toggle at once. When
    // expandable, hovering reveals a chevron arrow at the
    // right edge; clicking the arrow opens the detail /
    // available-devices list and never toggles (Pratik
    // Dec 23). Right-click / Right key are aliases for the
    // arrow; there is no press-and-press gesture.
    component Capsule: Rectangle {
        id: tile
        property string label: ""
        property string subtitle: ""
        property string icon: "check"
        property bool on: false
        property bool available: true
        property bool expandable: false
        // AT name for the arrow, e.g. "Wi-Fi networks".
        property string expandName: ""
        property string editKey: ""
        // Batch757 (F1/F5/F6): presented = cascade settled in
        // the owning pane; live is the ONE gate every route
        // (mouse, Keys, AT, dwell) reads -- Edit Controls and
        // a missing radio are inert everywhere, not just for
        // the mouse. Off/unavailable never greys the tile
        // (Pratik Dec 23): glass + label stay full strength.
        property bool presented: true
        // Detail capsule: Back key returns to main (F9).
        property bool detailBack: false
        // Off slash: Wi-Fi/Bluetooth carry it on macOS;
        // Focus never does (callers set slash:false).
        property bool slash: true
        readonly property bool rtl:
            Qt.application.layoutDirection === Qt.RightToLeft
        // Gen740 gate: Wi-Fi/Bluetooth arrows expanded
        // NOTHING in the VM -- live required `available`,
        // and with no radio (or radio off) the arrow
        // MouseArea was disabled and expand() returned.
        // macOS grammar (Pratik Dec 23): the arrow always
        // opens the detail card (available networks /
        // devices, honest Off/empty state); only the
        // pill TOGGLE needs the radio. live = presented/
        // open/not-editing; activate() gates on available.
        readonly property bool live: tile.presented
            && !win.editing
            && ShellState.controlCentreOpen
        LayoutMirroring.enabled: tile.rtl
        LayoutMirroring.childrenInherit: true
        signal clicked()
        signal expanded()
        function activate() {
            if (!tile.live || !tile.available) return
            if (!win.capsuleActionAllowed()) return
            tile.dwellCancel()
            tile.clicked()
        }
        function expand() {
            if (!tile.live || !tile.expandable) return
            if (!win.capsuleActionAllowed()) return
            tile.dwellCancel()
            tile.expanded()
        }
        onLiveChanged: if (!tile.live) {
            tile.dwellCancel(); tile.spaceArmed = false }
        property bool spaceArmed: false
        height: 60; radius: height / 2
        color: (tileArea.containsMouse
                || arrowArea.containsMouse) && tile.live
               ? win.ccGlassHover : win.ccGlass
        border.color: win.ccBorder
        border.width: 1
        opacity: 1.0
        scale: (tileArea.pressed || arrowArea.pressed)
               && tile.live ? Theme.pressScale : 1.0
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springSnap
            damping: Theme.springDamping; epsilon: 0.002 } }
        Behavior on color { ColorAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
        Accessible.role: Accessible.CheckBox
        Accessible.checkable: true
        Accessible.checked: tile.on && tile.available
        // No Accessible.disabled in QtQuick: the disabled
        // state derives from Item.enabled (assigning it
        // failed the whole shell load, Dec 26).
        Accessible.focusable: tile.live
        Accessible.name: win.clean(tile.label)
            + (tile.subtitle !== "" ? ", " + tile.subtitle : "")
        Accessible.description: tile.expandable
            ? "Click to turn " + (tile.on ? "off" : "on")
              + ". Click the arrow, right-click, or press "
              + (tile.rtl ? "Left" : "Right")
              + " when focused, for "
              + (tile.expandName !== "" ? tile.expandName
                                         : "details") + "."
            : "Click to turn " + (tile.on ? "off" : "on") + "."
        Accessible.onPressAction: tile.activate()
        activeFocusOnTab: Theme.keyboardNavigation && tile.live
        // Batch757 (F9): Space arms on press, fires on
        // release (Esc cancels); no auto-repeat strobe, no
        // Ctrl/Cmd/Alt activation. Forward key expands (or
        // moves focus when not expandable), Back key returns
        // from detail / moves focus back. RTL swaps both.
        Keys.onPressed: event => {
            if (event.isAutoRepeat) { event.accepted = true; return }
            if (event.modifiers & (Qt.ControlModifier
                    | Qt.MetaModifier | Qt.AltModifier)) {
                event.accepted = false; return }
            tile.dwellCancel()
            var fwd = tile.rtl ? Qt.Key_Left : Qt.Key_Right
            var back = tile.rtl ? Qt.Key_Right : Qt.Key_Left
            if (event.key === Qt.Key_Space) {
                tile.spaceArmed = true; event.accepted = true
            } else if (event.key === Qt.Key_Return
                       || event.key === Qt.Key_Enter) {
                tile.activate(); event.accepted = true
            } else if (event.key === fwd) {
                if (tile.expandable) tile.expand()
                else {
                    var n = tile.nextItemInFocusChain(true)
                    if (n) n.forceActiveFocus() }
                event.accepted = true
            } else if (event.key === back) {
                if (tile.detailBack) win.view = "main"
                else {
                    var b = tile.nextItemInFocusChain(false)
                    if (b) b.forceActiveFocus() }
                event.accepted = true
            } else if (event.key === Qt.Key_Escape) {
                tile.spaceArmed = false; event.accepted = false
            } else event.accepted = false
        }
        Keys.onReleased: event => {
            if (event.key === Qt.Key_Space && tile.spaceArmed) {
                tile.spaceArmed = false
                tile.activate()
                event.accepted = true
            }
        }
        // Dwell control: same 1.2 s rest-to-click as CircleBtn.
        // Batch757 (F6): press/Keys/wheel/gate-loss cancel, a
        // dwell fire suppresses the following click (no
        // rest-then-click double toggle), leaving the arrow
        // strip back onto the pill re-arms, >8px movement
        // after a fire re-arms without exit.
        property real dwellProgress: 0
        property bool dwellDone: false
        property bool dwellSuppressClick: false
        property real dwellX: 0
        property real dwellY: 0
        NumberAnimation { id: tileDwellAnim; target: tile
            property: "dwellProgress"; from: 0; to: 1
            duration: Theme.dwellMs
            onFinished: { tile.dwellDone = true
                if (Theme.dwellControl && tile.live) {
                    tile.dwellSuppressClick = true
                    tile.activate() } } }
        function dwellStart(x, y) {
            tile.dwellX = x; tile.dwellY = y
            if (Theme.dwellControl && tile.live
                    && !tile.dwellDone)
                tileDwellAnim.restart()
        }
        function dwellCancel() {
            tileDwellAnim.stop(); tile.dwellProgress = 0
            tile.dwellDone = false
        }
        CcPieceShadow { hostHeight: tile.height
            hostRadius: tile.radius }
        CcGlass { anchors.fill: parent; radius: tile.radius
                  hovered: tileArea.containsMouse }
        Rectangle { id: circle; width: 39; height: 39; radius: 20
            anchors.left: parent.left; anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            // Blue circle on, grey circle off -- tile glass
            // and label never change (Pratik Dec 23).
            color: tile.on && tile.available
                   ? Theme.accent : win.ccOffDisc
            border.color: win.ccBorder
            border.width: 1
            scale: tile.on && tile.available ? 1.0 : 0.92
            Behavior on scale { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.002 } }
            Behavior on color { ColorAnimation {
                duration: Theme.reduceMotion ? 0
                                             : Theme.fadeMs } }
            CcGlass { anchors.fill: parent; radius: 20
                strength: 0.8
                veil: circle.color; overGlass: true
                backdrop: !(tile.on && tile.available) }
            Rectangle { visible: !tile.on && tile.slash
                anchors.centerIn: parent; width: 24; height: 2
                radius: 1; rotation: -45; color: win.ccInk; z: 2 }
            GlassUI.GlassIcon { anchors.centerIn: parent
                   name: tile.icon
                   weight: tile.on && tile.available
                           ? "fill" : "bold"
                   width: 24; height: 24
                   color: tile.on && tile.available
                          ? "white" : win.ccInk } }
        // Batch757 (F8): one elided label line + subtitle
        // always fit the 60px pill; the arrow strip's 36px
        // is reserved so text never runs under the chevron.
        Column { anchors.left: circle.right
                 anchors.leftMargin: 10
                 anchors.right: parent.right
                 anchors.rightMargin: tile.expandable ? 36 : 8
                 anchors.verticalCenter: parent.verticalCenter
                 spacing: 1; clip: true
            Text { textFormat: Text.PlainText; text: win.clean(tile.label); color: win.ccInk
                style: win.ccTextStyle; styleColor: win.ccHalo
                   elide: Text.ElideRight; maximumLineCount: 1
                   Accessible.ignored: true
                   width: parent.width
                   font.family: Theme.font; font.pixelSize: 16
                   font.bold: true }
            Text { textFormat: Text.PlainText; text: win.clean(tile.subtitle)
                visible: tile.subtitle !== ""
                style: win.ccTextStyle; styleColor: win.ccHalo
                font.weight: win.ccMutedWeight
                   Accessible.ignored: true
                   color: win.ccMuted; elide: win.rtl ? Text.ElideLeft : Text.ElideRight
                   maximumLineCount: 1; width: parent.width
                   font.family: Theme.font; font.pixelSize: 14 } }
        // Dwell pause filling along the capsule foot
        // (mirrored in RTL by LayoutMirroring above).
        Rectangle { height: 2; radius: 1; color: Theme.accent
            anchors.left: parent.left; anchors.leftMargin: 18
            anchors.bottom: parent.bottom; anchors.bottomMargin: 4
            width: (parent.width - 36) * tile.dwellProgress
            visible: tile.dwellProgress > 0 && !tile.dwellDone }
        // Batch757 (F2): the arrow boundary is visible at
        // rest (hairline divider + muted chevron), full
        // strength on hover/focus/press -- touch and
        // no-hover users see where toggle ends and the
        // detail list begins (Pratik Dec 23 arrow grammar).
        Rectangle { id: arrowDivider; width: 1
            height: parent.height - 24
            anchors.right: parent.right
            anchors.rightMargin: 36
            anchors.verticalCenter: parent.verticalCenter
            color: win.ccBorder
            opacity: tile.expandable && !win.editing ? 0.7 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.reduceMotion ? 0
                                             : Theme.fadeMs } } }
        GlassUI.GlassIcon { name: "chevron-right"
            width: 14; height: 14
            anchors.right: parent.right; anchors.rightMargin: 7
            anchors.verticalCenter: parent.verticalCenter
            haloColor: win.ccHalo
            color: arrowArea.containsMouse || arrowBtn.activeFocus
                   || arrowArea.pressed
                   ? win.ccInk : win.ccMuted
            opacity: tile.expandable && !win.editing
                     ? (tileArea.containsMouse
                        || arrowArea.containsMouse
                        || arrowBtn.activeFocus
                        || arrowArea.pressed ? 1 : 0.55)
                     : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.reduceMotion ? 0
                                             : Theme.fadeMs } } }
        // Batch757 (F10): focus ring above the CcGlass
        // backdrop canvas, never the root 1px border under it.
        Rectangle { id: capsuleFocusRing
            anchors.fill: parent; anchors.margins: -2
            radius: tile.radius + 2; color: "transparent"
            border.color: Theme.focusRing; border.width: 2
            visible: tile.activeFocus || tile.spaceArmed
            z: 10 }
        MinusBadge { editKey: tile.editKey; editName: tile.label
            x: tile.rtl ? tile.width - 15 : -6 }
        MouseArea { id: tileArea; anchors.fill: parent
            enabled: tile.live
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
                             | Qt.MiddleButton
            onEntered: tile.dwellStart(mouseX, mouseY)
            onExited: { tile.dwellCancel()
                        tile.dwellSuppressClick = false }
            onPositionChanged: mouse => {
                if (Math.abs(mouse.x - tile.dwellX) > 8
                        || Math.abs(mouse.y - tile.dwellY) > 8) {
                    tile.dwellDone = false
                    tile.dwellStart(mouse.x, mouse.y) } }
            onPressed: tile.dwellCancel()
            onWheel: wheel => { tile.dwellCancel()
                                wheel.accepted = true }
            onDoubleClicked: mouse => { mouse.accepted = true }
            // Plain click toggles at once; right-click is an
            // alias for the arrow; middle is swallowed.
            onClicked: mouse => {
                if (mouse.button === Qt.MiddleButton) return
                if (tile.dwellSuppressClick) {
                    tile.dwellSuppressClick = false; return }
                if (mouse.button === Qt.RightButton) tile.expand()
                else tile.activate() } }
        // Arrow button: focusable Item + hit strip above
        // tileArea so the click can never fall through and
        // toggle. Hovering it cancels dwell (aiming at the
        // arrow is not resting on the toggle); leaving it
        // back onto the pill re-arms dwell (F6).
        Item { id: arrowBtn
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 36
            visible: tile.expandable
            property bool spaceArmed: false
            activeFocusOnTab: Theme.keyboardNavigation
                              && tile.live && tile.expandable
            Accessible.role: Accessible.Button
            Accessible.name: tile.expandName !== ""
                ? tile.expandName : tile.label + " details"
            // No Accessible.disabled in QtQuick: the disabled
            // state derives from Item.enabled (assigning it
            // failed the whole shell load, Dec 26).
            Accessible.focusable: tile.live && tile.expandable
            Accessible.onPressAction: tile.expand()
            Keys.onPressed: event => {
                if (event.isAutoRepeat) {
                    event.accepted = true; return }
                if (event.modifiers & (Qt.ControlModifier
                        | Qt.MetaModifier | Qt.AltModifier)) {
                    event.accepted = false; return }
                tile.dwellCancel()
                if (event.key === Qt.Key_Space) {
                    arrowBtn.spaceArmed = true
                    event.accepted = true
                } else if (event.key === Qt.Key_Return
                           || event.key === Qt.Key_Enter) {
                    tile.expand(); event.accepted = true
                } else if (event.key === (tile.rtl
                           ? Qt.Key_Right : Qt.Key_Left)) {
                    tile.forceActiveFocus()
                    event.accepted = true
                } else event.accepted = false
            }
            Keys.onReleased: event => {
                if (event.key === Qt.Key_Space
                        && arrowBtn.spaceArmed) {
                    arrowBtn.spaceArmed = false
                    tile.expand()
                    event.accepted = true
                }
            }
            Rectangle { anchors.fill: parent
                anchors.margins: 2; radius: 18
                color: "transparent"
                border.color: Theme.focusRing; border.width: 2
                visible: arrowBtn.activeFocus
                         || arrowBtn.spaceArmed
                z: 10 }
            MouseArea { id: arrowArea; anchors.fill: parent
                enabled: tile.live && tile.expandable
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                onEntered: tile.dwellCancel()
                onExited: mouse => {
                    if (tileArea.containsMouse && tile.live)
                        tile.dwellStart(arrowBtn.x + mouse.x,
                                        mouse.y) }
                onPressed: tile.dwellCancel()
                onWheel: wheel => { tile.dwellCancel()
                                    wheel.accepted = true }
                onDoubleClicked: mouse => {
                    mouse.accepted = true }
                onClicked: mouse => {
                    if (mouse.button === Qt.MiddleButton) return
                    tile.expand() } } }
    }

    // One available-device row in the Wi-Fi / Bluetooth
    // detail list (Pratik Dec 23: arrow opens the list).
    // Glass pill, icon disc, name + muted state, check when
    // connected, lock when secured. Plain click acts.
    component DeviceRow: Rectangle {
        id: drow
        property bool glassPill: true
        property string label: ""
        property string subtitle: ""
        property string icon: "wifi"
        property bool connected: false
        property bool secured: false
        signal clicked()
        height: 52; radius: 18
        color: drowArea.containsMouse ? win.ccGlassHover : win.ccGlass
        border.color: drow.activeFocus ? Theme.focusRing : win.ccBorder
        border.width: 1
        scale: drowArea.pressed ? Theme.pressScale : 1.0
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springSnap
            damping: Theme.springDamping; epsilon: 0.002 } }
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Accessible.role: Accessible.Button
        Accessible.name: win.clean(drow.label)
            + (drow.subtitle !== "" ? ". " + win.clean(drow.subtitle) : "")
        Accessible.description: win.clean(drow.label) // batch892 F6 full name
        onActiveFocusChanged: if (activeFocus) win.ensureDeviceVisible(drow)
        Keys.onPressed: event => {
            if (event.key === Qt.Key_PageDown) { win.scrollDevices(0.9); event.accepted = true }
            else if (event.key === Qt.Key_PageUp) { win.scrollDevices(-0.9); event.accepted = true }
            else if (event.key === Qt.Key_Home) { win.scrollDevices(-2); event.accepted = true }
            else if (event.key === Qt.Key_End) { win.scrollDevices(2); event.accepted = true } }
        Accessible.onPressAction: drow.clicked()
        activeFocusOnTab: Theme.keyboardNavigation
        Keys.onSpacePressed: drow.clicked()
        Keys.onReturnPressed: drow.clicked()
        Keys.onEnterPressed: drow.clicked()
        CcPieceShadow { hostHeight: drow.height
            hostRadius: drow.radius }
        CcGlass { anchors.fill: parent; radius: drow.radius
                  hovered: drowArea.containsMouse }
        Rectangle { width: 34; height: 34; radius: 17
            anchors.left: parent.left; anchors.leftMargin: 9
            anchors.verticalCenter: parent.verticalCenter
            color: drow.connected ? Theme.accent : win.ccOffDisc
            border.color: win.ccBorder; border.width: 1
            GlassUI.GlassIcon { anchors.centerIn: parent
                name: drow.icon; width: 19; height: 19
                weight: drow.connected ? "fill" : "bold"
                color: drow.connected ? "white" : win.ccInk } }
        Column { anchors.left: parent.left; anchors.leftMargin: 54
                 anchors.right: parent.right; anchors.rightMargin: 40
                 anchors.verticalCenter: parent.verticalCenter
                 spacing: 1
            // Radio names are untrusted (batch706): SSID /
            // Bluetooth name is chosen by a nearby stranger;
            // PlainText, never AutoText -- <img src=...> in a
            // name must show literally, not fetch on open.
            Text { textFormat: Text.PlainText
                text: win.clean(drow.label); color: win.ccInk
                style: win.ccTextStyle; styleColor: win.ccHalo
                elide: win.rtl ? Text.ElideLeft : Text.ElideRight; width: parent.width
                Accessible.ignored: true
                font.family: Theme.font; font.pixelSize: 15
                font.bold: true }
            Text { textFormat: Text.PlainText
                text: win.clean(drow.subtitle); visible: drow.subtitle !== ""
                style: win.ccTextStyle; styleColor: win.ccHalo
                font.weight: win.ccMutedWeight
                Accessible.ignored: true
                color: win.ccMuted; elide: win.rtl ? Text.ElideLeft : Text.ElideRight
                width: parent.width
                font.family: Theme.font; font.pixelSize: 13 } }
        GlassUI.GlassIcon { visible: drow.connected
            name: "check"; width: 16; height: 16
            anchors.right: parent.right; anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            haloColor: win.ccHalo; color: win.ccInk }
        GlassUI.GlassIcon { visible: !drow.connected && drow.secured
            name: "lock"; width: 14; height: 14
            anchors.right: parent.right; anchors.rightMargin: 15
            anchors.verticalCenter: parent.verticalCenter
            haloColor: win.ccHalo; color: win.ccMuted }
        HoverHandler { id: drowHover }
        Rectangle { id: fullNameTip; z: 9 // batch892 F6 long-name route
            visible: (drowHover.hovered || drow.activeFocus) && drow.label.length > 28
            anchors.left: parent.left; anchors.leftMargin: 12
            anchors.bottom: parent.top; anchors.bottomMargin: 4
            width: Math.min(parent.width - 24, tipText.implicitWidth + 16); height: 26; radius: 8
            color: Theme.glassStrong; border.color: win.ccBorder; border.width: 1
            Text { textFormat: Text.PlainText; id: tipText; anchors.centerIn: parent; text: win.clean(drow.label)
                color: win.ccInk; font.family: Theme.font; font.pixelSize: 13 } }
        MouseArea { id: drowArea; anchors.fill: parent
            hoverEnabled: true
            onClicked: drow.clicked() }
    }

    // Clear CC: pills float directly on wallpaper, no panel slab
    // behind them (screenshot study); each pill is its own glass.
    // Click-away (mac grammar): a click on the panel surface
    // outside its content closes it. Without this a mapped but
    // invisible/stuck panel had no pointer recovery at all --
    // its transparent surface swallowed icon clicks and only
    // Escape (if the surface had keys) could dismiss it
    // (Pratik Dec 20 2026). Content controls sit above (z)
    // and consume their own clicks first.
    MouseArea { anchors.fill: parent; z: -1
                onClicked: ShellState.closePanel("controlcentre") }
    // batch892 F8: Accessible pane. material:false MUST stay
    // live code (Dec 27 gen734: it sat after // on this line,
    // so GlassPanel defaulted material:true and painted a
    // whole-dialog Theme.glass slab + hairline behind the
    // floating pills -- f-0057 has no slab, pills on wallpaper).
    GlassPanel { id: panel; Accessible.role: Accessible.Pane
        Accessible.name: "Control Centre"
        color: "transparent"; borderColor: "transparent"
        shadow: false; material: false
        swipePages: win.open
        opacity: win.open ? 1 : 0
        scale: win.open ? 1 : 0.96
        transformOrigin: Item.TopRight
        transform: Translate { y: win.open ? 0 : -14
            Behavior on y { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { NumberAnimation {
            duration: win.open ? Theme.panelInMs : Theme.panelOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
        anchors.topMargin: 45; anchors.bottomMargin: 8

        Item { id: viewport; anchors.fill: parent; clip: true
            LayoutMirroring.enabled: win.rtl; LayoutMirroring.childrenInherit: true // batch892 F10
            Text { textFormat: Text.PlainText; id: liveRegion; visible: false; text: win.announceText; font.family: Theme.font // batch892 F8 live region
                Accessible.role: Accessible.AlertMessage; Accessible.name: win.announceText }
            Keys.onPressed: event => { // batch892 F2 spatial + type-ahead (focused control handles first)
                if (event.key === Qt.Key_Down) event.accepted = win.moveFocusSpatial(0, 1)
                else if (event.key === Qt.Key_Up) event.accepted = win.moveFocusSpatial(0, -1)
                else if (event.key === Qt.Key_Left && win.view !== "main") event.accepted = win.moveFocusSpatial(win.rtl ? 1 : -1, 0)
                else if (event.key === Qt.Key_Right && win.view !== "main") event.accepted = win.moveFocusSpatial(win.rtl ? -1 : 1, 0)
                else if (event.text && event.text.length === 1 && /[a-zA-Z0-9]/.test(event.text)
                         && !(win.activeFocusItem && win.activeFocusItem.objectName === "pickerSearch"))
                    event.accepted = win.typeAhead(event.text) }
            // Main pane slides left out; detail slides in from the right.
            Item { id: mainPane; width: viewport.width; height: viewport.height
                // Batch105: visible toggled with the view, so the
                // recede slide/fade below was dead code on exit
                // (instant cut into detail/add). Stay visible
                // while fading to 0; settled detail/add state is
                // invisible exactly as before (no ghost
                // clutter under the detail content).
                visible: win.view === "main" || win.view === "edit"
                         || opacity > 0.01
                // Receded pane is scenery: without this its controls
                // still took tab focus and clicks under the detail.
                enabled: win.view === "main" || win.view === "edit"
                // Parallax recession, not a full-width exit:
                // slides/scales back while fading out (batch105).
                x: win.view === "main" || win.view === "edit" ? 0 : -viewport.width * 0.28
                opacity: win.view === "main" || win.view === "edit" ? 1 : 0
                scale: win.view === "main" || win.view === "edit" || Theme.reduceMotion ? 1 : 0.97
                transformOrigin: Item.Left
                Behavior on scale { enabled: !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springPanel
                    damping: Theme.springDamping; epsilon: 0.002 } }
                Behavior on x { enabled: !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springPanel
                    damping: Theme.springDamping; epsilon: 0.25 } }
                Behavior on opacity { NumberAnimation {
                    duration: Theme.reduceMotion ? 0 : 140
                    easing.type: Easing.OutQuint } }
                // Batch802 F3: in edit, inset 6px top/left so
                // first-row/left-column minus badges (x/y -6,
                // hit ring to -12) render whole inside the
                // clipped viewport instead of losing their
                // corner; main view geometry untouched.
                Flickable { id: mainFlick; anchors.fill: parent; clip: true // batch892 F9 short-display scroll
                    contentHeight: mainCol.implicitHeight; boundsBehavior: Flickable.StopAtBounds
                Column { id: mainCol; width: mainFlick.width; spacing: 12
                    anchors.leftMargin: win.view === "edit" ? 6 : 0
                    anchors.topMargin: win.view === "edit" ? 6 : 0
                    // Rows 1-2: Wi-Fi + Bluetooth pills left (the
                    // only connectivity controls, Pratik Dec 23),
                    // tall Now Playing card right spanning both.
                    Row { id: rowTop; width: parent.width; spacing: 16
                        opacity: win.stages[0]
                        transform: Translate { y: (1 - win.stages[0]) * 12 }
                        Column { id: leftTop; spacing: 12
                            // Collapse when the user removed both
                            // pills in Edit Controls (no dead gap
                            // beside Now Playing).
                            width: win.isShown("wifi")
                                   || win.isShown("bluetooth") ? 153 : 0
                            // Click toggles at once; arrow opens
                            // the networks list. No radio (VM):
                            // pill stays full strength, never an
                            // unavailable label, but inert
                            // (batch757 F5); list reads
                            // "No networks found".
                            Capsule { id: wifiTile; width: parent.width
                                visible: win.isShown("wifi")
                                editKey: "wifi"
                                label: "Wi-Fi"; icon: "wifi"
                                expandable: true
                                expandName: "available Wi-Fi networks"
                                on: System.wifiOn
                                available: System.wifiAvailable
                                presented: win.view === "main"
                                           && win.stages[0] > 0.99
                                // Batch757 (F4): joined SSID
                                // like macOS, else On/Off.
                                subtitle: !System.wifiOn ? "Off"
                                    : System.wifiSsid !== ""
                                      ? System.wifiSsid : "On"
                                onClicked: win.status =
                                    System.setWifi(!System.wifiOn) ? ""
                                    : "Wi-Fi couldn't change"
                                onExpanded: win.view = "wifi" }
                            Capsule { id: btTile; width: parent.width
                                visible: win.isShown("bluetooth")
                                editKey: "bluetooth"
                                label: "Bluetooth"; icon: "bluetooth"
                                expandable: true
                                expandName: "available Bluetooth devices"
                                on: System.bluetoothOn
                                available: System.bluetoothAvailable
                                presented: win.view === "main"
                                           && win.stages[0] > 0.99
                                subtitle: !System.bluetoothOn
                                    ? "Off"
                                    : win.bluetoothConnectedName
                                          !== ""
                                      ? win.bluetoothConnectedName
                                      : "On"
                                onClicked: win.status =
                                    System.setBluetooth(!System.bluetoothOn)
                                    ? "" : "Bluetooth couldn't change"
                                onExpanded: win.view = "bluetooth" }
                        }
                        // Now Playing: live MPRIS backend (src/mpris.*,
                        // org.mpris.MediaPlayer2.* on the session bus).
                        // No player = honest "Nothing playing" + Open
                        // Music; a player shows its real title/artist/
                        // artwork and transport drives that player.
                        Column { id: rightTop; spacing: 12
                            width: parent.width - leftTop.width - 16
                        Rectangle { id: nowPlaying
                            property bool glassPill: true
                            visible: win.isShown("nowplaying")
                            width: parent.width
                            height: 132
                            radius: 27; color: win.ccGlass
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                            border.color: nowPlaying.activeFocus
                                ? Theme.focusRing : win.ccBorder
                            border.width: nowPlaying.activeFocus ? 1 : 1
                            Accessible.role: Accessible.Button
                            Accessible.name: Mpris.available
                                ? "Now Playing. " + win.clean(Mpris.title !== ""
                                      ? Mpris.title : "Unknown title")
                                  + (Mpris.artist !== ""
                                      ? " by " + win.clean(Mpris.artist) : "")
                                  + ". " + Mpris.playbackStatus + "."
                                : "Now Playing. Nothing playing. Open Music."
                            Accessible.ignored: true // batch892 card: transport is the one Tab/AT stop (F2)
                            activeFocusOnTab: false
                            Keys.onSpacePressed: nowPlaying.activate()
                            Keys.onReturnPressed: nowPlaying.activate()
                            Keys.onEnterPressed: nowPlaying.activate()
                            function activate() {
                                if (win.editing) return
                                if (Mpris.available) {
                                    if (Mpris.canPlayPause) Mpris.playPause()
                                    else win.status =
                                        "This player can't play or pause"
                                } else { ShellState.closeOverlays()
                                         Apps.launchExec("glass-music") } }
                            CcPieceShadow { hostHeight: nowPlaying.height
                                hostRadius: nowPlaying.radius }
                            CcGlass { anchors.fill: parent; radius: 27 }
                            MinusBadge { editKey: "nowplaying"
                                         editName: "Now Playing" }
                            Column { anchors.fill: parent; anchors.margins: 14
                                     spacing: 4
                                // Artwork: tinted glass + music note
                                // whenever no real art is showing --
                                // idle ("Not Playing") included, never
                                // an empty outline square (the note
                                // used to require Mpris.available, so
                                // the common idle tile rendered a
                                // cheap blank box in both modes);
                                // real art covers it. Fill is the
                                // mode-aware off-disc step: white 0.10
                                // was invisible on the light pill.
                                Rectangle { width: 46; height: 46; radius: 10
                                    clip: true
                                    color: win.ccOffDisc
                                    border.color: win.ccBorder
                                    border.width: 1
                                    Image { id: artImg; anchors.fill: parent
                                        source: Mpris.artUrl
                                        fillMode: Image.PreserveAspectCrop
                                        sourceSize.width: 92
                                        sourceSize.height: 92
                                        asynchronous: true
                                        visible: status === Image.Ready }
                                    GlassUI.GlassIcon {
                                        anchors.centerIn: parent
                                        name: "music"; width: 22; height: 22
                                        color: Mpris.available
                                               ? win.ccInk : win.ccMuted
                                        visible: artImg.status
                                                 !== Image.Ready }
                                }
                                // Player text is untrusted (batch701):
                                // PlainText, never AutoText -- a title
                                // carrying <img src=...> markup must
                                // show literally, not fetch it.
                                Text { textFormat: Text.PlainText; text: win.clean(!Mpris.available
                                           ? "Not Playing"
                                           : Mpris.title !== "" ? Mpris.title
                                           : "Unknown title")
                                       color: win.ccInk; elide: win.rtl ? Text.ElideLeft : Text.ElideRight
                                       width: parent.width
                                       style: win.ccTextStyle; styleColor: win.ccHalo
                                       font.family: Theme.font; font.pixelSize: 15
                                       font.bold: true }
                                Text { visible: Mpris.available
                                    textFormat: Text.PlainText
                                    style: win.ccTextStyle; styleColor: win.ccHalo
                                    font.weight: win.ccMutedWeight
                                       text: win.clean(Mpris.artist !== "" ? Mpris.artist
                                           : Mpris.album !== "" ? Mpris.album
                                           : Mpris.playerName)
                                       color: win.ccMuted
                                       elide: win.rtl ? Text.ElideLeft : Text.ElideRight
                                       width: parent.width
                                       font.family: Theme.font; font.pixelSize: Theme.callout }
                                Row { spacing: Math.max(8, (parent.width - 84) / 2)
                                      topPadding: 2
                                    Repeater {
                                        model: ["prev", "play", "next"]
                                        Item { id: transport
                                            required property string modelData
                                            readonly property bool usable:
                                                transport.modelData === "prev"
                                                ? Mpris.canPrev
                                                : transport.modelData === "next"
                                                ? Mpris.canNext
                                                : Mpris.canPlayPause
                                            width: 28; height: 28
                                            opacity: 1 // batch892 transport glyph-dim only (F7), tile never greys
                                            Behavior on opacity {
                                                NumberAnimation {
                                                    duration: Theme.fadeMs } }
                                            scale: transportArea.pressed
                                                   && transport.usable
                                                   ? 0.88 : 1.0
                                            Behavior on scale {
                                                enabled: !Theme.reduceMotion
                                                SpringAnimation {
                                                    spring: Theme.springSnap
                                                    damping: Theme.springDamping
                                                    epsilon: 0.002 } }
                                            Accessible.role: Accessible.Button
                                            Accessible.name: transport.modelData
                                                === "prev" ? "Previous track"
                                                : transport.modelData === "next"
                                                ? "Next track"
                                                : Mpris.playbackStatus
                                                  === "Playing" ? "Pause"
                                                : "Play"
                                            Accessible.description:
                                                transport.usable ? ""
                                                : Mpris.available
                                                  ? "Can't be used for this player"
                                                  : "Nothing playing"
                                            // Keyboard/AT route to the
                                            // same action (and the same
                                            // honest status when the
                                            // control is unusable);
                                            // focusable even then so
                                            // the reason is discoverable.
                                            Accessible.onPressAction:
                                                transport.activate()
                                            activeFocusOnTab:
                                                Theme.keyboardNavigation
                                            Keys.onSpacePressed:
                                                transport.activate()
                                            Keys.onReturnPressed:
                                                transport.activate()
                                            Keys.onEnterPressed:
                                                transport.activate()
                                            function activate() {
                                                if (win.editing) return
                                                if (!transport.usable) {
                                                    win.status = Mpris.available
                                                        ? "That control can't be used for this player"
                                                        : "Nothing is playing"
                                                } else if (transport.modelData
                                                               === "prev")
                                                    Mpris.previous()
                                                else if (transport.modelData
                                                             === "next")
                                                    Mpris.next()
                                                else Mpris.playPause() }
                                            Rectangle {
                                                anchors.fill: parent
                                                anchors.margins: -3
                                                radius: Theme.radiusSmall; color: "transparent"
                                                visible: transport.activeFocus
                                                border.color: Theme.focusRing
                                                border.width: Theme.focusBorderWidth }
                                            MacGlyph { anchors.centerIn: parent
                                                kind: transport.modelData
                                                      === "play"
                                                      && Mpris.playbackStatus
                                                         === "Playing"
                                                      ? "pause"
                                                      : transport.modelData
                                                width: transport.modelData === "play"
                                                       ? 23 : 21
                                                height: width
                                                tint: transport.usable ? win.ccInk : win.ccMuted
                                                haloColor: win.ccHalo }
                                            MouseArea { id: transportArea
                                                anchors.fill: parent
                                                anchors.margins: -4
                                                onClicked:
                                                    transport.activate() } }
                                    }
                                }
                            }
                            MouseArea { id: npArea; anchors.fill: parent; z: -1
                                onClicked: nowPlaying.activate() } // batch892 F7 same verb mouse/key/AT
                        }
                        }
                    }
                    // Row: Stage + Dark Mode + Screenshot
                    // circles, Focus capsule on the right.
                    // (Stage lived under Now Playing beside the
                    // removed mirroring circle; with connectivity
                    // down to Wi-Fi/Bluetooth only, the circles
                    // share one row -- no dead space, f-0057
                    // proportions kept.)
                    Row { id: rowFocus; width: parent.width; spacing: 10
                        opacity: win.stages[1]
                        transform: Translate { y: (1 - win.stages[1]) * 12 }
                        CircleBtn { width: 60; height: 60
                            presented: win.stages[1] > 0.99
                            visible: win.isShown("stage")
                            editKey: "stage"
                            macGlyph: "stage"
                            name: "Stage"
                            description:
                                "Recent-apps strip on the desktop"
                            on: win.stageOn
                            onClicked: {
                                ShellPrefs.sharedSet(
                                    "customize/desktop-dock-stage-manager",
                                    !win.stageOn)
                                win.loadPrefs() } }
                        CircleBtn { width: 60; height: 60
                            presented: win.stages[1] > 0.99
                            visible: win.isShown("dark")
                            editKey: "dark"
                            macGlyph: "darkmode"; name: "Dark Mode"
                            description: Theme.light
                                ? "Turn on Dark Mode"
                                : "Turn off Dark Mode"
                            on: !Theme.light
                            onClicked: {
                                Theme.light = !Theme.light
                                ShellPrefs.setAppearanceLight(Theme.light) } }
                        CircleBtn { width: 60; height: 60
                            presented: win.stages[1] > 0.99
                            visible: win.isShown("screenshot")
                            editKey: "screenshot"
                            icon: "screenshot"; name: "Screenshot"
                            checkable: false
                            description: "Open Screenshot"
                            onClicked: {
                                ShellState.closeOverlays()
                                Apps.launchExec("glass-screenshot") } }
                        Capsule { id: focusTile; width: parent.width
                                - (win.isShown("stage") ? 70 : 0)
                                - (win.isShown("dark") ? 70 : 0)
                                - (win.isShown("screenshot") ? 70 : 0)
                            visible: win.isShown("focus")
                            editKey: "focus"
                            // Grey moon disc off, blue on;
                            // subtitle always present so the
                            // label never jumps (batch757 F4).
                            label: Notifications.focusMode
                                   && Notifications.focusModeName !== ""
                                   ? Notifications.focusModeName : "Focus"
                            icon: "focus"; expandable: true; slash: false
                            expandName: "Focus details"
                            on: Notifications.focusMode
                            presented: win.view === "main"
                                       && win.stages[1] > 0.99
                            subtitle: Notifications.focusMode
                                      ? "On" : "Off"
                            onClicked: Notifications.setFocusMode(
                                           !Notifications.focusMode)
                            onExpanded: win.view = "focus" }
                    }
                    // Display card: label inside top-left, slider inside.
                    Rectangle { id: displayCard; width: parent.width; height: 66
                        visible: win.isShown("display")
                        property bool glassPill: true
                        radius: 21; color: win.ccGlass
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        border.color: win.ccBorder; border.width: 1
                        opacity: win.stages[2]
                        transform: Translate { y: (1 - win.stages[2]) * 12 }
                        CcPieceShadow { hostHeight: displayCard.height
                            hostRadius: displayCard.radius }
                        CcGlass { anchors.fill: parent; radius: 21 }
                        MinusBadge { editKey: "display"; editName: "Display" }
                        // Header click opens detail, but a DRAG
                        // starting here must not: batch3 drags that
                        // began a few px high (over the label row,
                        // missing the slider) released as a click
                        // and opened Display instead of dragging.
                        Item { id: displayHeader; anchors.top: parent.top // batch892 F3 real button
                            anchors.left: parent.left
                            anchors.right: parent.right; height: 30
                            enabled: !win.editing
                            activeFocusOnTab: Theme.keyboardNavigation && !win.editing
                            Accessible.role: Accessible.Button
                            Accessible.name: "Display details"
                            Accessible.onPressAction: win.view = "display"
                            Keys.onSpacePressed: win.view = "display"
                            Keys.onReturnPressed: win.view = "display"
                            Keys.onEnterPressed: win.view = "display"
                            Rectangle { anchors.fill: parent; anchors.margins: 2; radius: 12
                                color: "transparent"; visible: displayHeader.activeFocus
                                border.color: Theme.focusRing; border.width: Theme.focusBorderWidth }
                            GlassUI.GlassIcon { name: "chevron-right"
                                width: 13; height: 13; anchors.right: parent.right
                                anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                                haloColor: win.ccHalo; color: win.ccMuted }
                            MouseArea { anchors.fill: parent
                            property real pressX: 0
                            property real pressY: 0
                            property bool dragged: false
                            onPressed: e => { pressX = e.x
                                pressY = e.y; dragged = false }
                            onPositionChanged: e => {
                                if (Math.abs(e.x - pressX) > 6
                                        || Math.abs(e.y - pressY) > 6)
                                    dragged = true }
                            onClicked: if (!dragged)
                                           win.view = "display" } }
                        Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 16
                            style: win.ccTextStyle; styleColor: win.ccHalo
                               anchors.top: parent.top; anchors.topMargin: 11
                               text: "Display"; color: win.ccInk
                               font.family: Theme.font; font.pixelSize: 15
                               font.bold: true }
                        SliderLike { id: brightSlider
                            anchors.left: parent.left
                            anchors.leftMargin: 16
                            anchors.right: parent.right; anchors.rightMargin: 16
                            anchors.bottom: parent.bottom; anchors.bottomMargin: 7
                            icon: "sun"; iconRight: "sun"
                            label: "Display brightness"
                            enabled: System.brightness >= 0 && !win.editing
                            editing: win.editing
                            unavailable: System.brightness < 0
                            value: System.brightness >= 0 ? System.brightness : 0
                            // Backend set*() runs CLIs synchronously;
                            // debounce drags, commit on release.
                            onMoved: v => { brightTimer.pending = v
                                brightTimer.source = brightSlider
                                if (!brightTimer.running) brightTimer.start() }
                            // Batch662 F2: Esc/cancel restores
                            // the pre-drag value, timer stopped
                            // so no debounced commit lands after.
                            onCancelled: v => { brightTimer.stop()
                                if (System.brightness !== v)
                                    win.status = System.setBrightness(v)
                                        ? "" : "Brightness couldn't change" }
                            whiteFill: true
                            ink: win.ccInk; haloColor: win.ccHalo
                            fillColor: win.ccSliderFill
                            trackColor: win.ccSliderTrack
                            onReleased: v => { brightTimer.stop()
                                var okB = System.setBrightness(v)
                                win.status = okB
                                    ? "" : "Brightness couldn't change"
                                if (!okB) brightSlider.revertToBackend() } }
                    }
                    // Sound card: same as Display.
                    Rectangle { id: soundCard; width: parent.width; height: 66
                        visible: win.isShown("sound")
                        property bool glassPill: true
                        radius: 21; color: win.ccGlass
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        border.color: win.ccBorder; border.width: 1
                        opacity: win.stages[3]
                        transform: Translate { y: (1 - win.stages[3]) * 12 }
                        CcPieceShadow { hostHeight: soundCard.height
                            hostRadius: soundCard.radius }
                        CcGlass { anchors.fill: parent; radius: 21 }
                        MinusBadge { editKey: "sound"; editName: "Sound" }
                        Item { id: soundHeader; anchors.top: parent.top // batch892 F3 real button
                            anchors.left: parent.left
                            anchors.right: parent.right; height: 30
                            enabled: !win.editing
                            activeFocusOnTab: Theme.keyboardNavigation && !win.editing
                            Accessible.role: Accessible.Button
                            Accessible.name: "Sound details"
                            Accessible.onPressAction: win.view = "sound"
                            Keys.onSpacePressed: win.view = "sound"
                            Keys.onReturnPressed: win.view = "sound"
                            Keys.onEnterPressed: win.view = "sound"
                            Rectangle { anchors.fill: parent; anchors.margins: 2; radius: 12
                                color: "transparent"; visible: soundHeader.activeFocus
                                border.color: Theme.focusRing; border.width: Theme.focusBorderWidth }
                            GlassUI.GlassIcon { name: "chevron-right"
                                width: 13; height: 13; anchors.right: parent.right
                                anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                                haloColor: win.ccHalo; color: win.ccMuted }
                            MouseArea { anchors.fill: parent
                            property real pressX: 0
                            property real pressY: 0
                            property bool dragged: false
                            onPressed: e => { pressX = e.x
                                pressY = e.y; dragged = false }
                            onPositionChanged: e => {
                                if (Math.abs(e.x - pressX) > 6
                                        || Math.abs(e.y - pressY) > 6)
                                    dragged = true }
                            onClicked: if (!dragged)
                                           win.view = "sound" } }
                        Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 16
                            style: win.ccTextStyle; styleColor: win.ccHalo
                               anchors.top: parent.top; anchors.topMargin: 11
                               text: "Sound"; color: win.ccInk
                               font.family: Theme.font; font.pixelSize: 15
                               font.bold: true }
                        SliderLike { id: volSlider
                            anchors.left: parent.left; anchors.leftMargin: 16
                            anchors.right: parent.right; anchors.rightMargin: 16
                            anchors.bottom: parent.bottom; anchors.bottomMargin: 7
                            label: System.volumeMuted ? "Sound volume, muted"
                                                       : "Sound volume"
                            icon: System.volumeMuted ? "sound-mute" : "sound"
                            iconRight: "sound"
                            enabled: System.volume >= 0 && !win.editing
                            editing: win.editing
                            unavailable: System.volume < 0
                            value: System.volume >= 0 ? System.volume : 0
                            onMoved: v => { volTimer.pending = v
                                volTimer.source = volSlider
                                // Batch662 F4: adjusting volume
                                // unmutes (macOS); was silent at
                                // 80% with the mute glyph showing.
                                if (v > 0 && System.volumeMuted)
                                    System.setMuted(false)
                                if (!volTimer.running) volTimer.start() }
                            onCancelled: v => { volTimer.stop()
                                if (System.volume !== v)
                                    win.status = System.setVolume(v)
                                        ? "" : "Volume couldn't change" }
                            whiteFill: true
                            ink: win.ccInk; haloColor: win.ccHalo
                            fillColor: win.ccSliderFill
                            trackColor: win.ccSliderTrack
                            onReleased: v => { volTimer.stop()
                                if (v > 0 && System.volumeMuted)
                                    System.setMuted(false)
                                var okV = System.setVolume(v)
                                win.status = okV
                                    ? "" : "Volume couldn't change"
                                // Exactly one ping per change.
                                if (okV) System.playEarcon("volume")
                                else volSlider.revertToBackend() }
                            // Tap small speaker = mute toggle.
                            onLeadingClicked: win.status =
                                System.setMuted(!System.volumeMuted)
                                ? "" : "Sound couldn't change" }
                    }
                    // Status embeds the SSID (batch706): PlainText.
                    Text { textFormat: Text.PlainText
                        text: win.clean(win.status); color: win.ccMuted
                        style: win.ccTextStyle; styleColor: win.ccHalo
                        font.weight: win.ccMutedWeight
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text
                           visible: win.status !== ""
                           opacity: win.stages[5]
                           anchors.horizontalCenter: parent.horizontalCenter
                           horizontalAlignment: Text.AlignHCenter
                           width: parent.width; wrapMode: Text.Wrap // batch892 status
                           font.family: Theme.font; font.pixelSize: Theme.subhead }
                    // Edit mode (video 01:59): same grid in place,
                    // minus badges (on each control), 8 empty slot
                    // circles, + opens the Add Controls picker.
                    Grid { visible: win.view === "edit"
                        anchors.horizontalCenter: parent.horizontalCenter
                        columns: 4; spacing: 1
                        Repeater { model: 8
                            Rectangle { id: emptySlot
                                width: 78; height: 78; radius: 39
                                // Batch61: the 0.55 dim belongs
                                // to the plate only. On the whole
                                // slot it also dimmed the + glyph
                                // (unhaloed) and Add label, which
                                // washed pale over lavender in
                                // Dark same-wallpaper harness
                                // (Done beside them stayed crisp).
                                // Plate/border/CcGlass keep the
                                // exact 0.55; ink renders full
                                // strength with the batch43 halo.
                                readonly property color plate:
                                    slotHover.hovered
                                    ? win.ccGlassHover : win.ccGlass
                                readonly property color rim:
                                    emptySlot.activeFocus
                                    ? Theme.focusRing : win.ccBorder
                                color: Qt.rgba(plate.r, plate.g,
                                               plate.b, plate.a * 0.55)
                                border.color: Qt.rgba(rim.r, rim.g,
                                               rim.b, rim.a * 0.55)
                                border.width: 1
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } }
                                // Empty slots are Add targets, not
                                // dead blank circles (batch3 t28):
                                // + glyph, click opens the picker.
                                Accessible.ignored: true // batch892 slot mouse-only, Add Controls is sole stop (F2)
                                activeFocusOnTab: false // batch892 slot
                                CcGlass { anchors.fill: parent
                                          radius: 39; dim: 0.55
                                          hovered: slotHover.hovered }
                                Column { anchors.centerIn: parent
                                         spacing: 1
                                    GlassUI.GlassIcon {
                                        anchors.horizontalCenter:
                                            parent.horizontalCenter
                                        name: "plus"; width: 18; height: 18
                                        color: win.ccInk
                                        haloColor: win.ccHalo }
                                    Text { textFormat: Text.PlainText; anchors.horizontalCenter:
                                               parent.horizontalCenter
                                           style: win.ccTextStyle; styleColor: win.ccHalo
                                           text: "Add"; color: win.ccMuted
                                           font.family: Theme.font
                                           font.pixelSize: 12
                                           font.weight: Font.DemiBold } }
                                HoverHandler { id: slotHover }
                                MouseArea { anchors.fill: parent
                                    onClicked: win.view = "add" } } } }
                    Rectangle { id: emptyMainAdd; visible: !win.anyShown && win.view === "main" // batch892 F9
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 180; height: 36; radius: 18; color: win.ccGlass
                        border.color: emptyMainAdd.activeFocus ? Theme.focusRing : win.ccBorder; border.width: 1
                        Accessible.role: Accessible.Button; Accessible.name: "Add a control"
                        Accessible.onPressAction: win.view = "add"
                        activeFocusOnTab: Theme.keyboardNavigation && visible
                        Keys.onSpacePressed: win.view = "add"
                        Keys.onReturnPressed: win.view = "add"
                        Keys.onEnterPressed: win.view = "add"
                        Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: "Add a control"; color: win.ccInk
                            style: win.ccTextStyle; styleColor: win.ccHalo
                            font.family: Theme.font; font.pixelSize: 14; font.bold: true }
                        MouseArea { anchors.fill: parent; onClicked: win.view = "add" } }
                    Row { anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 8
                        opacity: win.stages[5]
                        transform: Translate { y: (1 - win.stages[5]) * 12 }
                        Rectangle { id: addBtn
                            visible: win.view === "edit"
                            property bool glassPill: true
                            width: 24; height: 24; radius: 12
                            color: addHover.hovered ? win.ccGlassHover
                                                    : win.ccGlass
                            border.color: addBtn.activeFocus
                                ? Theme.focusRing : win.ccBorder
                            border.width: addBtn.activeFocus ? 1 : 1
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                            Accessible.role: Accessible.Button
                            Accessible.name: "Add Controls"
                            Accessible.onPressAction: win.view = "add"
                            activeFocusOnTab: Theme.keyboardNavigation
                            Keys.onSpacePressed: win.view = "add"
                            Keys.onReturnPressed: win.view = "add"
                            Keys.onEnterPressed: win.view = "add"
                            CcPieceShadow { hostHeight: addBtn.height
                                hostRadius: addBtn.radius }
                            CcGlass { anchors.fill: parent; radius: 12
                                      hovered: addHover.hovered }
                            // Batch61: same washed + class as
                            // the empty slots above.
                            GlassUI.GlassIcon { anchors.centerIn: parent
                                name: "plus"; width: 13; height: 13
                                color: win.ccInk
                                haloColor: win.ccHalo }
                            HoverHandler { id: addHover }
                            MouseArea { anchors.fill: parent
                                anchors.margins: -6
                                onClicked: win.view = "add" } }
                        Rectangle { id: editBtn
                            property bool glassPill: true
                            width: Math.max(118, editText.implicitWidth + 36)
                            height: 30; radius: 15
                            color: editHover.hovered ? win.ccGlassHover
                                                     : win.ccGlass
                            border.color: editBtn.activeFocus
                                ? Theme.focusRing : win.ccBorder
                            border.width: editBtn.activeFocus ? 1 : 1
                            scale: editArea.pressed
                                   ? Theme.pressScaleIcon : 1.0
                            Behavior on scale {
                                enabled: !Theme.reduceMotion
                                SpringAnimation {
                                spring: Theme.springSnap
                                damping: Theme.springDamping
                                epsilon: 0.002 } }
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                            Accessible.role: Accessible.Button
                            Accessible.name: win.view === "edit"
                                ? "Done editing controls"
                                : "Edit Controls"
                            Accessible.onPressAction:
                                win.view = win.view === "edit"
                                           ? "main" : "edit"
                            activeFocusOnTab: Theme.keyboardNavigation
                            Keys.onSpacePressed: win.view = win.view === "edit" ? "main" : "edit"
                            Keys.onReturnPressed: win.view = win.view === "edit" ? "main" : "edit"
                            Keys.onEnterPressed: win.view = win.view === "edit" ? "main" : "edit"
                            CcPieceShadow { hostHeight: editBtn.height
                                hostRadius: editBtn.radius }
                            CcGlass { anchors.fill: parent; radius: 15
                                veil: editBtn.color }
                            Text { textFormat: Text.PlainText; id: editText; anchors.centerIn: parent
                                style: win.ccTextStyle; styleColor: win.ccHalo
                                   text: win.view === "edit" ? "Done"
                                         : "Edit Controls"
                                   color: win.ccInk
                                   font.family: Theme.font
                                   font.pixelSize: 13
                                   font.weight: Font.DemiBold }
                            HoverHandler { id: editHover }
                            MouseArea { id: editArea; anchors.fill: parent
                                onClicked: win.view =
                                    win.view === "edit" ? "main" : "edit" } }
                    }
                }
                }
                GlassScrollBar { target: mainFlick; anchors.right: parent.right
                    anchors.top: parent.top; anchors.bottom: parent.bottom } }
            // Batch802 F6: brief pointer shield over the
            // reflowed grid after a badge removal, so a
            // double-tap's second hit cannot remove whatever
            // slid under the pointer or click-away the panel.
            // Keyboard/AT unaffected; 350ms only.
            MouseArea { anchors.fill: parent; z: 20
                visible: win.badgeShield && win.view === "edit"
                enabled: visible
                acceptedButtons: Qt.LeftButton
                                 | Qt.RightButton | Qt.MiddleButton
                onWheel: event => { event.accepted = true }
                onClicked: mouse => { mouse.accepted = true } }

            // Detail pane: replaces panel content, slides in from right.
            Item { id: detailPane; width: viewport.width; height: viewport.height
                // Batch105: same visible-cut on Back — stay
                // visible while the exit slide fades to 0;
                // settled main/edit/add invisible as before.
                // enabled stays gated: no clicks/focus in exit.
                visible: (win.view !== "main" && win.view !== "edit"
                         && win.view !== "add") || opacity > 0.01
                enabled: win.view !== "main" && win.view !== "edit" && win.view !== "add"
                x: win.view === "main" || win.view === "edit" || win.view === "add" ? viewport.width : 0
                opacity: win.view === "main" || win.view === "edit" || win.view === "add" ? 0 : 1
                Behavior on x { enabled: !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springPanel
                    damping: Theme.springDamping; epsilon: 0.25 } }
                Behavior on opacity { NumberAnimation {
                    duration: Theme.reduceMotion ? 0 : 140
                    easing.type: Easing.OutQuint } }
                Column { id: detailCol; anchors.fill: parent; spacing: 12
                    Row { spacing: 10
                        opacity: win.detailStages[0]
                        transform: Translate { x: (1 - win.detailStages[0]) * 10 }
                        Rectangle { id: backBtn; width: 30; height: 30; radius: 15
                            color: backHover.hovered ? win.ccGlassHover : win.ccGlass
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                            scale: backArea.pressed ? Theme.pressScaleIcon : 1
                            Behavior on scale { enabled: !Theme.reduceMotion
                                SpringAnimation {
                                spring: Theme.springSnap
                                damping: Theme.springDamping; epsilon: 0.002 } }
                            Accessible.role: Accessible.Button
                            Accessible.name: "Back to Control Centre"
                            Accessible.onPressAction: win.goBack()
                            activeFocusOnTab: Theme.keyboardNavigation
                            border.color: activeFocus ? Theme.focusRing
                                                      : win.ccBorder
                            border.width: activeFocus ? 1 : 1
                            Keys.onSpacePressed: win.goBack()
                            Keys.onReturnPressed: win.goBack()
                            Keys.onEnterPressed: win.goBack()
                            CcPieceShadow { hostHeight: parent.height
                                hostRadius: parent.radius }
                            CcGlass { anchors.fill: parent; radius: 15
                                      hovered: backHover.hovered }
                            // Batch64: back disc is translucent
                            // ccGlass, not a saturated fill -- the
                            // white chevron washed pale Dark over
                            // the mint/lavender band beside the
                            // haloed detail title; ccHalo.
                            GlassUI.GlassIcon { anchors.centerIn: parent
                                name: "chevron-left"; width: 16; height: 16
                                haloColor: win.ccHalo
                                color: win.ccInk }
                            HoverHandler { id: backHover }
                            MouseArea { id: backArea; anchors.fill: parent
                                anchors.margins: -4
                                onClicked: win.goBack() } }
                        Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                            style: win.ccTextStyle; styleColor: win.ccHalo
                               Accessible.role: Accessible.StaticText
                               Accessible.name: text
                               color: win.ccInk; font.family: Theme.font
                               font.pixelSize: Theme.title2; font.bold: true
                               opacity: win.detailStages[2]
                           transform: Translate { y: (1 - win.detailStages[2]) * 10 }
                           text: win.view === "wifi" ? "Wi-Fi"
                                   : win.view === "bluetooth" ? "Bluetooth"
                                   : win.view === "focus" ? "Focus"
                                   : win.view === "display" ? "Display"
                                   : win.view === "sound" ? "Sound"
                                   : "Edit Controls" } }
                    // Focus detail only: click toggles. Wi-Fi /
                    // Bluetooth expansions carry NO off/on
                    // capsule (Pratik Dec 26) -- the tile itself
                    // is the toggle; the arrow shows only the
                    // available list in the bordered card below.
                    Capsule { width: parent.width
                        opacity: win.detailStages[1]
                        transform: Translate { y: (1 - win.detailStages[1]) * 10 }
                        visible: win.view === "focus"
                        // Batch757: Focus keeps its mode name.
                        label: Notifications.focusMode
                                 && Notifications.focusModeName !== ""
                               ? Notifications.focusModeName : "Focus"
                        icon: "focus"
                        slash: false
                        detailBack: true
                        available: true
                        presented: win.detailStages[1] > 0.99
                        on: Notifications.focusMode
                        subtitle: on ? "On" : "Off"
                        onClicked: Notifications.setFocusMode(
                            !Notifications.focusMode) }
                    // Available devices (arrow target): real
                    // backend rows -- System.wifiNetworks /
                    // bluetoothDevices, scan on entry. Empty
                    // states are honest ("No networks found"),
                    // never an unavailable label.
                    // Bordered card/popover (Pratik Dec 26,
                    // macOS Wi-Fi-menu grammar): the arrow
                    // expansion is this card and nothing else
                    // -- heading + available rows only, hairline
                    // border, clear glass, no shadow.
                    Rectangle { id: deviceCard; width: parent.width
                        visible: win.view === "wifi"
                                 || win.view === "bluetooth"
                        opacity: win.detailStages[2]
                        transform: Translate { y: (1 - win.detailStages[2]) * 10 }
                        height: listCol.implicitHeight + 28
                        radius: 21; color: win.ccGlass
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        border.color: win.ccBorder; border.width: 1
                        CcGlass { anchors.fill: parent; radius: 21 }
                        Column { id: listCol; spacing: 10
                            anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.right: parent.right
                            anchors.rightMargin: 14
                            anchors.top: parent.top
                            anchors.topMargin: 14
                        Text { textFormat: Text.PlainText; width: parent.width
                            visible: win.view === "wifi"
                                     || win.view === "bluetooth"
                            opacity: win.detailStages[2]
                            style: win.ccTextStyle; styleColor: win.ccHalo
                            Accessible.role: Accessible.StaticText
                            Accessible.name: text
                            color: win.ccInk; font.family: Theme.font
                            font.pixelSize: 15; font.bold: true
                            text: win.view === "wifi"
                                  ? "Available networks"
                                  : "Available devices" }
                        Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                            visible: (win.view === "wifi"
                                      && (!System.wifiOn
                                          || System.wifiNetworks.length === 0))
                                     || (win.view === "bluetooth"
                                         && (!System.bluetoothOn
                                             || System.bluetoothDevices.length === 0))
                            opacity: win.detailStages[2]
                            style: win.ccTextStyle; styleColor: win.ccHalo
                            font.weight: win.ccMutedWeight
                            Accessible.role: Accessible.StaticText
                            Accessible.name: text
                            color: win.ccMuted; font.family: Theme.font
                            font.pixelSize: Theme.callout; lineHeight: 1.35
                            text: win.view === "wifi"
                                ? !System.wifiOn
                                  ? "Wi-Fi is off."
                                  : System.wifiScanning
                                    ? "Looking for networks…"
                                    : "No networks found."
                                : !System.bluetoothOn
                                  ? "Bluetooth is off."
                                  : System.bluetoothScanning
                                    ? "Looking for devices…"
                                    : "No devices found." }
                        Flickable { id: deviceFlick; width: parent.width; clip: true
                            visible: (win.view === "wifi" && System.wifiOn
                                      && System.wifiNetworks.length > 0)
                                     || (win.view === "bluetooth"
                                         && System.bluetoothOn
                                         && System.bluetoothDevices.length > 0)
                            opacity: win.detailStages[2]
                            height: Math.min(deviceCol.implicitHeight, 352)
                            contentHeight: deviceCol.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            Column { id: deviceCol; width: parent.width
                                     spacing: 8
                                Repeater {
                                    model: win.view === "wifi"
                                           ? System.wifiNetworks
                                           : System.bluetoothDevices
                                    DeviceRow { width: deviceCol.width
                                        required property var modelData
                                        required property int index
                                        icon: win.view === "wifi"
                                              ? "wifi" : "bluetooth"
                                        label: win.view === "wifi"
                                            ? modelData.ssid
                                            : (modelData.name !== ""
                                               ? modelData.name
                                               : modelData.address)
                                        connected: win.view === "wifi"
                                            ? modelData.active
                                            : modelData.connected
                                        secured: win.view === "wifi"
                                                 && modelData.secured
                                        subtitle: (win.view === "wifi"
                                            ? (modelData.active
                                               ? "Connected"
                                               : modelData.secured
                                                 ? (modelData.known
                                                    ? "Known · Secured"
                                                    : "Secured")
                                                 : modelData.known
                                                   ? "Known" : "Open")
                                              + (modelData.signal > 0
                                                 ? " · " + modelData.signal + "%"
                                                 : "")
                                            : modelData.connected
                                              ? "Connected"
                                              : modelData.paired
                                                ? "Paired"
                                                : modelData.address)
                                            + win.duplicateSuffix(
                                                win.view === "wifi" ? System.wifiNetworks : System.bluetoothDevices,
                                                index, win.view === "wifi" ? "ssid" : "address") // batch892 F6
                                        onClicked: {
                                            if (win.view === "wifi") {
                                                if (modelData.active)
                                                    win.status = "Connected to "
                                                        + modelData.ssid
                                                else if (modelData.secured
                                                         && !modelData.known)
                                                    // Password never on
                                                    // argv: Settings asks.
                                                    win.openSettings("Wi-Fi")
                                                else win.status =
                                                    System.connectWifi(
                                                        modelData.ssid)
                                                    ? "Joining "
                                                      + modelData.ssid + "…"
                                                    : "Couldn't join "
                                                      + modelData.ssid
                                            } else if (modelData.connected)
                                                win.status =
                                                    System.disconnectBluetooth(
                                                        modelData.address)
                                                    ? "Disconnecting…"
                                                    : "Couldn't disconnect"
                                            else win.status =
                                                System.connectBluetooth(
                                                    modelData.address)
                                                ? "Connecting…"
                                                : "Couldn't connect" } } } } }
                        }
                        GlassScrollBar { target: deviceFlick // batch892 F6
                            anchors.right: parent.right
                            anchors.rightMargin: 2
                            y: 14 + deviceFlick.y
                            height: deviceFlick.height
                            visible: deviceFlick.visible } }
                    Rectangle { width: parent.width; height: 68
                        visible: win.view === "display" || win.view === "sound"
                        opacity: win.detailStages[2]
                        transform: Translate { y: (1 - win.detailStages[2]) * 10 }
                        radius: 21; color: win.ccGlass
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        border.color: win.ccBorder; border.width: 1
                        CcPieceShadow { hostHeight: parent.height
                            hostRadius: parent.radius }
                        CcGlass { anchors.fill: parent; radius: 21 }
                        Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 16
                            style: win.ccTextStyle; styleColor: win.ccHalo
                               anchors.top: parent.top; anchors.topMargin: 11
                               text: win.view === "display" ? "Brightness" : "Volume"
                               color: win.ccInk; font.family: Theme.font
                               font.pixelSize: Theme.fontSize; font.bold: true }
                        SliderLike { id: detailSlider
                            anchors.left: parent.left
                            anchors.leftMargin: 16
                            anchors.right: parent.right; anchors.rightMargin: 16
                            anchors.bottom: parent.bottom; anchors.bottomMargin: 7
                            icon: win.view === "display" ? "sun"
                                  : System.volumeMuted ? "sound-mute" : "sound"
                            iconRight: win.view === "display" ? "sun" : "sound"
                            whiteFill: true
                            ink: win.ccInk; haloColor: win.ccHalo
                            fillColor: win.ccSliderFill
                            trackColor: win.ccSliderTrack
                            label: win.view === "display"
                                   ? "Display brightness"
                                   : System.volumeMuted
                                     ? "Sound volume, muted"
                                     : "Sound volume"
                            enabled: win.view === "display"
                                     ? System.brightness >= 0 : System.volume >= 0
                            unavailable: win.view === "display"
                                     ? System.brightness < 0 : System.volume < 0
                            value: win.view === "display"
                                   ? Math.max(0, System.brightness)
                                   : Math.max(0, System.volume)
                            onMoved: v => {
                                if (win.view === "display") {
                                    brightTimer.pending = v
                                    brightTimer.source = detailSlider
                                    brightTimer.restart()
                                } else { volTimer.pending = v
                                         volTimer.source = detailSlider
                                         // Batch662 F4: unmute on adjust.
                                         if (v > 0 && System.volumeMuted)
                                             System.setMuted(false)
                                         volTimer.restart() } }
                            // Batch662 F2: cancel restores.
                            onCancelled: v => {
                                if (win.view === "display") {
                                    brightTimer.stop()
                                    if (System.brightness !== v)
                                        win.status = System.setBrightness(v)
                                            ? "" : "Brightness couldn't change"
                                } else { volTimer.stop()
                                    if (System.volume !== v)
                                        win.status = System.setVolume(v)
                                            ? "" : "Volume couldn't change" } }
                            onReleased: v => {
                                // Batch662 F3: failed detail
                                // commit reverts this knob (was
                                // status-only, knob kept lying).
                                if (win.view === "display") {
                                    brightTimer.stop()
                                    var okD = System.setBrightness(v)
                                    win.status = okD
                                        ? "" : "Brightness couldn't change"
                                    if (!okD)
                                        detailSlider.revertToBackend()
                                } else { volTimer.stop()
                                    if (v > 0 && System.volumeMuted)
                                        System.setMuted(false)
                                    var okS = System.setVolume(v)
                                    win.status = okS
                                        ? "" : "Volume couldn't change"
                                    if (okS)
                                        System.playEarcon("volume")
                                    else detailSlider.revertToBackend() } }
                            onLeadingClicked: if (win.view === "sound")
                                win.status = System.setMuted(!System.volumeMuted)
                                    ? "" : "Sound couldn't change" } }
                    // Display detail circles (video 01:44).
                    Row { visible: win.view === "display"; spacing: 18
                        anchors.horizontalCenter: parent.horizontalCenter
                        Column { spacing: 5
                            CircleBtn { width: 60; height: 60
                                presented: win.detailStages[3] > 0.99
                                anchors.horizontalCenter: parent.horizontalCenter
                                macGlyph: "darkmode"; name: "Dark Mode"
                                description: Theme.light
                                    ? "Turn on Dark Mode"
                                    : "Turn off Dark Mode"
                                on: !Theme.light
                                onClicked: {
                                    Theme.light = !Theme.light
                                    ShellPrefs.setAppearanceLight(
                                        Theme.light) } }
                            Text { textFormat: Text.PlainText; text: "Dark Mode"
                                style: win.ccTextStyle; styleColor: win.ccHalo
                                font.weight: win.ccMutedWeight
                                   anchors.horizontalCenter: parent.horizontalCenter
                                   color: win.ccInk; font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            Text { textFormat: Text.PlainText; text: Theme.light ? "Off" : "On"
                                style: win.ccTextStyle; styleColor: win.ccHalo
                                font.weight: win.ccMutedWeight
                                   anchors.horizontalCenter: parent.horizontalCenter
                                   color: win.ccMuted; font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        Column { spacing: 5
                            CircleBtn { width: 60; height: 60
                                presented: win.detailStages[3] > 0.99
                                anchors.horizontalCenter: parent.horizontalCenter
                                icon: "night"; name: "Night Shift"
                                on: win.nightShiftOn
                                description: win.nightShiftOn
                                    ? "Turn Night Shift off"
                                    : "Turn Night Shift on"
                                onClicked: {
                                    if (System.setNightShift(!win.nightShiftOn))
                                        win.status = ""
                                    else
                                        win.status = "Night Shift couldn't change"
                                    win.nightShiftOn
                                        = System.nightShiftEnabled() } }
                            Text { textFormat: Text.PlainText; text: "Night Shift"
                                style: win.ccTextStyle; styleColor: win.ccHalo
                                font.weight: win.ccMutedWeight
                                   anchors.horizontalCenter: parent.horizontalCenter
                                   color: win.ccInk; font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            Text { textFormat: Text.PlainText; text: win.nightShiftOn ? "On" : "Off"
                                style: win.ccTextStyle; styleColor: win.ccHalo
                                font.weight: win.ccMutedWeight
                                   anchors.horizontalCenter: parent.horizontalCenter
                                   color: win.ccMuted; font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                    }
                    // Focus detail: state row only, no invented
                    // durations the backend cannot honour.
                    Text { textFormat: Text.PlainText; visible: win.view === "focus"
                        style: win.ccTextStyle; styleColor: win.ccHalo
                        font.weight: win.ccMutedWeight
                           width: parent.width
                           text: Notifications.focusMode
                                 ? "Banners wait until you turn Focus off. "
                                   + Notifications.count + " waiting."
                                 : "Banners are shown."
                           color: win.ccMuted; font.family: Theme.font
                           font.pixelSize: Theme.callout
                           wrapMode: Text.Wrap }
                    // Status embeds the SSID (batch706): PlainText.
                    Text { textFormat: Text.PlainText
                        text: win.clean(win.status); color: win.ccMuted
                        style: win.ccTextStyle; styleColor: win.ccHalo
                        font.weight: win.ccMutedWeight
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text
                           visible: win.status !== ""
                           width: parent.width; wrapMode: Text.Wrap // batch892 status
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead }
                    // Floating pill (batch54): this detail
                    // footer sits directly on the wallpaper
                    // under the CC whisper veil, not in a card
                    // -- the in-card Theme.off wash + unhaloed
                    // white label read white-on-pale in Dark
                    // over the lavender band (same class as
                    // batch37 Edit Widgets; batch43 haloed CC
                    // Text sites but not this PillButton label).
                    // Compact floating = ccGlass veil over its
                    // own blurred backdrop + ccInk DemiBold at
                    // the same 24h size. No scrim/slab.
                    PillButton { opacity: win.detailStages[5]
                        enabled: win.detailStages[5] > 0.99
                        // No Settings footer inside the Wi-Fi /
                        // Bluetooth expansion (Dec 26: only the
                        // available list); other details keep it.
                        visible: win.view !== "wifi"
                                 && win.view !== "bluetooth"
                        floating: true; compact: true
                        backdropSurface: "controlcentre"
                        label: (win.view === "wifi" ? "Wi-Fi"
                            : win.view === "bluetooth" ? "Bluetooth"
                            : win.view === "focus" ? "Focus"
                            : win.view === "sound" ? "Sound"
                            : "Displays") + " Settings…"
                        onClicked: win.openSettings(
                            win.view === "wifi" ? "Wi-Fi"
                            : win.view === "bluetooth" ? "Bluetooth"
                            : win.view === "focus" ? "Focus"
                            : win.view === "sound" ? "Sound" : "Displays") }
                }
            }
            // Add Controls picker (video 26:43): category list +
            // control tiles with + badges; click + adds the
            // control back to the grid (drag-to-place is not
            // claimed). Done returns to in-place edit mode.
            // Batch52: the picker plate is a plain glassStrong
            // Rectangle (no GlassBackdrop blur), so wallpaper
            // stripes stay sharp under it and its category /
            // tile / footer lines sat unhaloed -- present tiles
            // dimmed to 0.62 washed pale over the lavender
            // band in Dark (batch43 haloed main/detail only;
            // banners/Stage/Dock-context/Search/Launcher field
            // scouted legible, not duplicated). Batch43 recipe
            // on picker text + tile glyphs; footer muted ink
            // white 0.88 Dark + DemiBold Dark only, Light
            // Raised white halo. No scrim/slab, veil untouched.
            // Batch104: picker popped in/out instantly
            // (visible: view) while the window springs
            // 339->640 wide; fade+scale like other pop
            // surfaces (popInMs/popOutMs, 0.97, TopRight
            // CC corner). enabled gates clicks/focus
            // during the exit fade; settled unchanged.
            Item { id: pickerPane; anchors.fill: parent
                visible: win.view === "add" || opacity > 0.01
                enabled: win.view === "add"
                opacity: win.view === "add" ? 1 : 0
                scale: win.view === "add" ? 1 : 0.97
                transformOrigin: Item.TopRight
                Behavior on opacity { NumberAnimation {
                    duration: win.view === "add"
                              ? Theme.popInMs : Theme.popOutMs
                    easing.type: Easing.OutQuint } }
                Behavior on scale { enabled: !Theme.reduceMotion
                    NumberAnimation { duration: win.view === "add"
                                          ? Theme.popInMs
                                          : Theme.popOutMs
                        easing.type: Easing.OutQuint } }
                Rectangle { anchors.fill: parent
                    anchors.margins: 2; radius: 24
                    property bool glassPill: true
                    // Milky rule: glassStrong already carries
                    // light-clear / light-tinted-milky / dark-
                    // translucent / dark-tint + solid RT totals
                    // (was white 0.80 in light at Clear = milky).
                    color: Theme.glassStrong
                    border.color: Theme.hairline; border.width: 1
                    GlassEdge { anchors.fill: parent; radius: 24 }
                    Column { anchors.fill: parent; anchors.margins: 16
                             spacing: 12
                        TextFieldLike { id: pickerSearch; objectName: "pickerSearch"
                            width: 240; height: 36
                            placeholder: "Search Controls"
                            // Empty-search Esc: TextFieldLike
                            // accepts it and emits this signal;
                            // unconnected, Esc was dead in the
                            // Add view (search holds focus).
                            // Same step as the Escape shortcut.
                            onEscapePressed: win.view = "edit"
                            onTextChanged: win.pickerQuery =
                                text.trim().toLowerCase() }
                        Row { width: parent.width
                              height: parent.height - 110; spacing: 14
                            Column { width: 190; spacing: 2
                                Repeater { model: ["All Controls",
                                        "Connectivity", "Focus",
                                        "Display & Brightness", "Sound",
                                        "Now Playing", "Desktop",
                                        "Utilities"]
                                    Rectangle { id: catRow
                                        required property string modelData
                                        width: 190; height: 32; radius: 9
                                        color: win.pickerCat
                                               === catRow.modelData
                                               ? Theme.selection
                                               : catHover.hovered
                                                 ? Theme.cardHover
                                                 : "transparent"
                                        border.color: catRow.activeFocus ? Theme.focusRing : "transparent"
                                        border.width: Theme.focusBorderWidth
                                        Accessible.role: Accessible.CheckBox
                                        Accessible.checked: win.pickerCat === catRow.modelData
                                        Accessible.name: catRow.modelData
                                        Accessible.onPressAction:
                                            win.pickerCat = catRow.modelData
                                        activeFocusOnTab:
                                            Theme.keyboardNavigation
                                        Keys.onSpacePressed:
                                            win.pickerCat = catRow.modelData
                                        Keys.onReturnPressed:
                                            win.pickerCat = catRow.modelData
                                        Keys.onEnterPressed:
                                            win.pickerCat = catRow.modelData
                                        Text { textFormat: Text.PlainText; anchors.left: parent.left
                                               anchors.leftMargin: 10
                                               anchors.verticalCenter:
                                                   parent.verticalCenter
                                               text: catRow.modelData
                                               color: Theme.text
                                               style: win.ccTextStyle
                                               styleColor: win.ccHalo
                                               font.family: Theme.font
                                               font.pixelSize: Theme.fontSize }
                                        HoverHandler { id: catHover }
                                        MouseArea { anchors.fill: parent
                                            onClicked: win.pickerCat =
                                                catRow.modelData } } } }
                            Flickable { id: pickerFlick
                                width: parent.width - 204
                                height: parent.height; clip: true
                                boundsBehavior: Flickable.StopAtBounds
                                contentHeight: pickerGrid.implicitHeight
                                Grid { id: pickerGrid; columns: 3
                                       spacing: 10
                                    Repeater { model: win.pickerResults
                                        Rectangle { id: tilePick
                                            required property var modelData
                                            width: 118; height: 84
                                            radius: 20; color: Theme.card
                                            border.color: tilePick.activeFocus ? Theme.focusRing : Theme.hairline
                                            border.width: tilePick.activeFocus ? Theme.focusBorderWidth : 1
                                            readonly property bool present:
                                                win.isShown(tilePick.modelData.key)
                                            opacity: present ? 0.62 : 1
                                            Accessible.role: Accessible.CheckBox
                                            Accessible.checked: tilePick.present
                                            Accessible.name:
                                                (present ? "Remove "
                                                         : "Add ")
                                                + tilePick.modelData.label
                                            Accessible.onPressAction:
                                                win.setShown(
                                                    tilePick.modelData.key,
                                                    !tilePick.present)
                                            activeFocusOnTab:
                                                Theme.keyboardNavigation
                                            Keys.onSpacePressed:
                                                win.setShown(
                                                    tilePick.modelData.key,
                                                    !tilePick.present)
                                            Keys.onReturnPressed:
                                                win.setShown(
                                                    tilePick.modelData.key,
                                                    !tilePick.present)
                                            Keys.onEnterPressed:
                                                win.setShown(
                                                    tilePick.modelData.key,
                                                    !tilePick.present)
                                            Column {
                                                anchors.centerIn: parent
                                                spacing: 7
                                                GlassUI.GlassIcon {
                                                    visible: !tilePick.modelData.macGlyph
                                                    anchors.horizontalCenter:
                                                        parent.horizontalCenter
                                                    name: tilePick.modelData.icon
                                                    width: 28; height: 28
                                                    haloColor: win.ccHalo
                                                    color: Theme.text }
                                                // Batch65: picker MacGlyph
                                                // (Stage/Dark Mode)
                                                // was the one unhaloed
                                                // glyph here -- present
                                                // tiles dim 0.62, so the
                                                // white slabs washed pale
                                                // Dark over lavender
                                                // beside haloed GlassIcon
                                                // tiles (same-wallpaper
                                                // harness). Same ccHalo.
                                                MacGlyph {
                                                    visible: !!tilePick.modelData.macGlyph
                                                    anchors.horizontalCenter:
                                                        parent.horizontalCenter
                                                    kind: tilePick.modelData.macGlyph || "stage"
                                                    width: 28; height: 28
                                                    haloColor: win.ccHalo
                                                    tint: Theme.text }
                                                Text { textFormat: Text.PlainText;
                                                    anchors.horizontalCenter:
                                                        parent.horizontalCenter
                                                    text: tilePick.modelData.label
                                                    color: Theme.text
                                                    style: win.ccTextStyle
                                                    styleColor: win.ccHalo
                                                    font.family: Theme.font
                                                    font.pixelSize: Theme.callout } }
                                            Rectangle { width: 22; height: 22
                                                radius: 11; x: -6; y: -6
                                                color: tilePick.present
                                                       ? Theme.glassStrong
                                                       : Theme.accent
                                                border.color: Theme.hairline
                                                border.width: 1
                                                GlassUI.GlassIcon {
                                                    anchors.centerIn: parent
                                                    name: tilePick.present
                                                          ? "check" : "plus"
                                                    width: 12; height: 12
                                                    // Batch60: present
                                                    // tile dims 0.62, so
                                                    // its check washed
                                                    // pale; halo it.
                                                    // Plus stays white-
                                                    // on-accent, no halo.
                                                    haloColor: tilePick.present
                                                               ? win.ccHalo
                                                               : "transparent"
                                                    color: tilePick.present
                                                           ? Theme.text
                                                           : "white" } }
                                            MouseArea { anchors.fill: parent
                                                onClicked: win.setShown(
                                                    tilePick.modelData.key,
                                                    !tilePick.present) } } } } }
                        }
                        Column { visible: win.pickerResults.length === 0; spacing: 8 // batch892 F5 empty state
                            anchors.horizontalCenter: parent.horizontalCenter
                            Text { textFormat: Text.PlainText; text: "No controls match \u201c" + win.clean(win.pickerQuery) + "\u201d."
                                color: win.ccMuted; style: win.ccTextStyle; styleColor: win.ccHalo
                                font.family: Theme.font; font.pixelSize: Theme.callout
                                anchors.horizontalCenter: parent.horizontalCenter }
                            PillButton { label: "Clear search"; anchors.horizontalCenter: parent.horizontalCenter
                                onClicked: win.resetPicker() } }
                        Row { width: parent.width
                            Text { textFormat: Text.PlainText; width: parent.width - donePick.width
                                   anchors.verticalCenter:
                                       parent.verticalCenter
                                   text: "Click a control to add or remove it."
                                   color: win.ccMuted
                                   style: win.ccTextStyle
                                   styleColor: win.ccHalo
                                   font.weight: win.ccMutedWeight
                                   font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            PillButton { id: donePick; label: qsTr("Done")
                                primary: true
                                onClicked: win.view = "edit" } }
                    } }
            }
        }
    }
    Timer { id: refreshTimer; interval: 900
            onTriggered: if (win.visible) System.refresh() }
    Shortcut { sequence: "Escape"; enabled: win.open
               onActivated: {
                   // Batch662 F2: Esc mid-drag cancels the
                   // drag and restores the pre-drag value;
                   // it must not close/back out instead.
                   if (brightSlider.pressed) brightSlider.cancelDrag()
                   else if (volSlider.pressed) volSlider.cancelDrag()
                   else if (detailSlider.pressed)
                       detailSlider.cancelDrag()
                   else if (win.view === "add") win.view = "edit"
                   else if (win.view !== "main" && win.view !== "edit") win.goBack()
                   else if (win.view === "edit") win.view = "main"
                   else ShellState.closeTopmost() } }
    Component.onCompleted: {
        Theme.light = ShellPrefs.appearanceLight()
        win.loadPrefs()
        var qa = ShellPrefs.getString("qa/cc-view", "")
        if (qa !== "") win.view = qa
    }
    onVisibleChanged: {
        if (visible) {
        // Open on the full main tile set unless a pending
        // detail (menu-bar Wi-Fi) was requested: never rely
        // on the hide-side reset alone (a missed hide/remap
        // reopened straight into Wi-Fi/Bluetooth only).
        if (ShellState.pendingCcView === ""
                && ShellPrefs.getString("qa/cc-view", "") === "")
            win.view = "main"
        win.applyPendingView()
        // Take keyboard focus on open: layer-shell OnDemand
        // alone grants focus only on interaction WITH this
        // surface, and the opening click landed on the menu
        // bar -- without this, typing/Escape went to the app
        // behind until the panel itself was clicked.
        win.requestActivate()
            win.status = ""; openDataTimer.restart()
            Qt.callLater(win.focusForView) // batch892 F1
            // Probes after first paint (Lane F Dec 22):
            // System.refresh() spawns nmcli/bluetoothctl/wpctl;
            // firing them on the visible frame made them compete
            // with the panel's own backdrop paints on a VM and
            // the panel never appeared. Last-known state paints
            // instantly; slices update when probes land.
            refreshTimer.restart()
            cascadeAnim.stop(); win.cascade = 1
        } else {
            brightSlider.cancelInteraction()
            volSlider.cancelInteraction()
            detailSlider.cancelInteraction()
            if (ShellPrefs.getString("qa/cc-view", "") === "") {
                win.view = "main"; win.status = ""; win.resetPicker() // batch892 F5
            }
        }
    }
}
