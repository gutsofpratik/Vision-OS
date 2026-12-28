// NO pragma ComponentBehavior: Bound here (hover segfault class,
// GlassSegmented Dec 20; Search click crashed whole shell in VMware).
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Accessibility Shortcuts panel (Settings > Accessibility >
// Accessibility Shortcut + Type to speak, shared a11y/*, live via
// watcher). Only features checked in Settings appear, and every
// toggle drives the real store: Screen reader = kaccessrc + Orca
// autostart (System), Zoom = KWin zoom effect (kwinrc, System),
// Colour filters = KWin colour-blindness correction (kwinrc,
// System, same store as the Settings row), Reduce motion = the
// shared a11y key Theme reads. Type to speak
// shows its field only while that row is on; Enter/Speak speaks
// via spd-say/espeak (System.speakTyped, gated there too).
// Opened from the menu-bar accessibility icon or Search actions.
// Switch control (Settings > Accessibility, shared a11y/*): while
// the row is on and this panel is open, focus scans the visible
// controls one at a time -- tiles, the Listen pill, the
// type-to-speak field and its Speak pill, Settings -- and
// Space/Return presses the highlighted control (ToggleTile/
// PillButton already handle those keys). Landing on the field
// holds the scan so typing is not stolen mid-sentence; Enter
// speaks and resumes the scan at the Speak pill, and leaving the
// field any other way resumes it too. The scan is this panel's,
// stated in the Settings row -- it does not claim system-wide
// switch access.
// Voice control (Settings > Accessibility + its Shortcut
// check, shared a11y/*): the tile writes the same key the
// Settings row writes; while on, Listen records one command
// and System runs it (lock, desktop, Spaces, volume, open a
// named app) -- on-device whisper, transcript never typed.
Window {
    id: win
    objectName: "accessibility"
    property bool open: ShellState.accessibilityOpen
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
    color: "transparent"; flags: Qt.FramelessWindowHint
    width: Math.min(356, Screen.width)
    // Cap by screen (Search/Menu grammar): every shortcut
    // checked + Type to speak + a status line overflowed a
    // short display with the Settings pill off-screen and no
    // way to reach it. The column scrolls inside the cap.
    // +2 height / cap (batch96): GlassPanel's shadow reaches
    // 14px below the panel but the bottom margin was 12, so
    // the faintest falloff layer was cut 2px short at the
    // surface edge. Window grows 2 and bottomMargin goes
    // 12 -> 14; panel position/size and capped panel height
    // (screen - 68) unchanged.
    height: Math.min(86 + mainCol.implicitHeight,
                     Math.min(Screen.height,
                              Math.max(96, Screen.height - 14)))
    Behavior on height { enabled: !Theme.reduceMotion && !Theme.softwareGlass
        SpringAnimation { spring: Theme.springPanel
        damping: Theme.springDamping; epsilon: 0.25 } }
    property bool showScreenReader: false
    property bool showZoom: true
    property bool showColourFilters: false
    property bool showReduceMotion: false
    property bool showVoiceControl: false
    property bool voiceControlOn: false
    property bool typeToSpeak: false
    property bool switchControl: false
    property int scanIndex: -1
    // batch862 F1: scan tracks target identity, not a bare
    // index into a list that changes when Voice toggles or a
    // Settings check flips (index skipped/repeated controls).
    property var scanTarget: null
    property bool scanPaused: false // manual input yields
    property bool scanApplying: false
    property bool speaking: false
    // Scan held on the type-to-speak field (see header): the
    // timer pauses until Enter speaks or focus leaves the field.
    property bool scanHold: false
    property bool screenReaderOn: false
    property bool zoomOn: false
    property bool colourFiltersOn: false
    property string status: ""
    // Batch44: this panel floats top-right on wallpaper
    // (GlassPanel Clear veil is a whisper, Theme.glass) and
    // its muted lines -- tile subtitles, dictation status,
    // the no-shortcut help line -- sat at white 0.72 with
    // no halo, washed grey-on-pale over the lavender band
    // in Dark (same class as NC batch38/41, Widgets
    // batch42, CC batch43; same study wallpaper proof).
    // CC recipe: Dark muted ink white 0.88 (Increase
    // Contrast / Light keep Theme.muted) + Text.Outline
    // black 0.65 halo on ink/muted lines + DemiBold muted
    // lines in Dark only. Light keeps dark ink + Raised
    // white halo + regular weight. No scrim/slab,
    // Clear/Tinted and the glass veil untouched.
    readonly property color panelMuted: Theme.increaseContrast
        || Theme.light ? Theme.muted : Qt.rgba(1, 1, 1, 0.88)
    // batch862 F9: RT/IC solid glass needs no halo (muddy
    // double edge); Clear/Tinted keep the batch44 recipe.
    readonly property int panelTextStyle:
        Theme.reduceTransparency || Theme.increaseContrast
        ? Text.Normal
        : Theme.light ? Text.Raised : Text.Outline
    readonly property color panelHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.65)
    // batch862 F7: Theme.danger #e5484d was 3.91:1 on white /
    // ~2.65:1 on the pale study-wallpaper band at 12px in
    // Light+Clear. Panel danger ink clears 4.5:1 on white
    // (Light) and black (Dark); IC uses the same strong ink.
    readonly property color panelDanger: Theme.light ? "#b42318" : "#ffa198"
    readonly property int panelMutedWeight: Theme.light
        ? Font.Normal : Font.DemiBold
    readonly property bool anyShortcut: win.showScreenReader
        || win.showZoom || win.showColourFilters
        || win.showReduceMotion || win.showVoiceControl
    function asBool(v, fallback) {
        if (v === undefined || v === null || v === "") return fallback
        return v === true || v === "true" || v === 1 || v === "1"
    }
    function pref(key, fallback) {
        return win.asBool(ShellPrefs.sharedGet("a11y/" + key, ""),
                          fallback)
    }
    function refreshPrefs() {
        win.showScreenReader = win.pref(
            "a11y-shortcut-screen-reader", false)
        win.showZoom = win.pref("a11y-shortcut-zoom", true)
        win.showColourFilters = win.pref(
            "a11y-shortcut-colour-filters", false)
        win.showReduceMotion = win.pref(
            "a11y-shortcut-reduce-motion", false)
        win.showVoiceControl = win.pref(
            "a11y-shortcut-voice-control", false)
        win.voiceControlOn = win.pref(
            "accessibility-voice-control", false)
        win.typeToSpeak = win.pref("accessibility-type-to-speak",
                                   false)
        if (!win.typeToSpeak) win.scanHold = false
        win.switchControl = win.pref(
            "accessibility-switch-control", false)
        win.screenReaderOn = System.screenReaderEnabled()
        win.zoomOn = System.zoomEffectEnabled()
        win.colourFiltersOn = System.colourFiltersEnabled()
        win.stopRecordingIfNeeded()
    }
    // batch862 F2: turning Voice off (tile or Settings check)
    // must not hide the only Stop while the mic keeps
    // recording. Stop first; the row also stays visible
    // while recording (listenRow) as the visible guarantee.
    function stopRecordingIfNeeded() {
        if (System.dictationState === "recording"
                && !(win.showVoiceControl && win.voiceControlOn))
            System.voiceControlToggle()
    }
    // batch862 F10: coalesce shared-pref echoes (incl. this
    // panel's own tile writes) instead of re-streaming three
    // config files per signal while open.
    function scheduleRefresh() { refreshTimer.restart() }
    Timer { id: refreshTimer; interval: 50
            onTriggered: if (win.open) win.refreshPrefs() }
    // refreshPrefs streams three config files; while the
    // panel is closed that is invisible work on every shared
    // -pref change. Mark dirty, refresh once on show (the
    // onVisibleChanged below already refreshes).
    property bool prefsDirty: false
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() {
                      if (win.open) win.scheduleRefresh()
                      else win.prefsDirty = true } }
    Component.onCompleted: win.refreshPrefs()
    onVisibleChanged: if (visible) {
        // Take keyboard focus on open: layer-shell OnDemand
        // alone grants focus only on interaction WITH this
        // surface, and the opening click landed on the menu
        // bar -- without this, typing/Escape went to the app
        // behind until the panel itself was clicked.
        win.requestActivate()
        flick.contentY = 0
        win.prefsDirty = false
        win.refreshPrefs(); win.status = ""
        // batch862 F1/F4: deterministic landing every open --
        // scan highlights the first target immediately (no
        // 1.6s dead air / stale mid-list resume); otherwise
        // focus the first control (field only when it is the
        // sole content besides Settings).
        win.resetScan()
        if (win.switchControl) win.scanStep()
        else win.focusFirstControl()
    }
    onActiveFocusItemChanged: {
        // batch862 F1: manual Tab/click/arrow focus pauses the
        // scan and re-anchors it on the user's control; it
        // resumes from there after two intervals.
        if (!win.open || !win.switchControl || win.scanApplying
                || !win.activeFocusItem
                || win.activeFocusItem === win.scanTarget)
            return
        var targets = win.scanTargets()
        if (targets.indexOf(win.activeFocusItem) >= 0) {
            win.scanTarget = win.activeFocusItem
            win.scanPaused = true
            scanPauseTimer.restart()
        }
    }
    Timer { id: scanPauseTimer; interval: 3200
            onTriggered: win.scanPaused = false }
    function resetScan() {
        win.scanIndex = -1; win.scanTarget = null
        win.scanHold = false; win.scanPaused = false
    }
    function focusFirstControl() {
        var targets = win.scanTargets()
        if (targets.length === 0) return
        // Field only when no tile precedes it (sole content).
        win.focusControl(targets[0])
    }
    function focusControl(target) {
        win.ensureVisible(target)
        win.scanApplying = true
        target.forceActiveFocus()
        win.scanApplying = false
    }
    function ensureVisible(target) {
        var p = target.mapToItem(mainCol, 0, 0)
        var maxY = Math.max(0, flick.contentHeight - flick.height)
        if (p.y < flick.contentY)
            flick.contentY = Math.max(0, p.y - 8)
        else if (p.y + target.height
                 > flick.contentY + flick.height)
            flick.contentY = Math.min(
                maxY, p.y + target.height - flick.height + 8)
    }
    // Switch-control scan targets, in panel order; only visible
    // controls take part. The Listen pill and the type-to-speak
    // row hide via their parent Row/Column, so their own
    // `visible` stays true -- gate them on the same conditions
    // that show the parents, never on the child's flag.
    function scanTargets() {
        var tiles = [screenReaderTile, zoomTile, colourTile,
                     reduceMotionTile, voiceTile]
        var out = []
        for (var i = 0; i < tiles.length; ++i)
            if (tiles[i].visible) out.push(tiles[i])
        if ((win.showVoiceControl && win.voiceControlOn)
                || System.dictationState === "recording")
            out.push(listenPill)
        if (win.typeToSpeak) {
            out.push(field)
            out.push(speakPill)
        }
        out.push(settingsButton)
        return out
    }
    function scanStep() {
        var targets = win.scanTargets()
        if (targets.length === 0) return
        var cur = targets.indexOf(win.scanTarget)
        win.scanIndex = (cur + 1) % targets.length
        var target = targets[win.scanIndex]
        win.scanTarget = target
        // Hold on the field: typing must not lose focus to the
        // next tick. Enter (field.onAccepted) or focus leaving
        // the field clears the hold.
        win.scanHold = target === field
        // Capped height: the scanned control may sit below
        // the fold; scroll it into view before focusing, or
        // switch control highlighted an invisible tile.
        win.focusControl(target)
    }
    function scrollTargetIntoView(target) {
        var p = target.mapToItem(mainCol, 0, 0)
        var maxY = Math.max(0, flick.contentHeight - flick.height)
        if (p.y < flick.contentY)
            flick.contentY = Math.max(0, p.y - 8)
        else if (p.y + target.height
                 > flick.contentY + flick.height)
            flick.contentY = Math.min(
                maxY, p.y + target.height - flick.height + 8)
    }
    // Batch657 F4: Full Keyboard Access arrow chain. Arrows
    // used to scroll the column while focus stayed on tile 1
    // and type-ahead did nothing. Arrows/Home/End now move
    // through the same panel order the switch scan uses,
    // scroll follows focus, type-ahead cycles tiles by label
    // initial. No new options -- focus movement only.
    readonly property bool anyTileFocused:
        screenReaderTile.activeFocus || zoomTile.activeFocus
        || colourTile.activeFocus || reduceMotionTile.activeFocus
        || voiceTile.activeFocus
    readonly property bool anyTileSpaceHeld:
        screenReaderTile.spaceHeld || zoomTile.spaceHeld
        || colourTile.spaceHeld || reduceMotionTile.spaceHeld
        || voiceTile.spaceHeld
    function focusTargets() {
        var all = win.scanTargets(); var out = []
        for (var i = 0; i < all.length; ++i)
            if (all[i].enabled !== false) out.push(all[i])
        return out
    }
    // batch862 F4 + batch657: moveFocus(dir) wraps through
    // scan targets from the active item; moveFocus(from,
    // delta) clamps from a tile (arrow chain, no wrap).
    function moveFocus(from, delta) {
        if (delta === undefined) {
            var dir = from
            var all = win.scanTargets()
            if (all.length === 0) return
            var cur = all.indexOf(win.activeFocusItem)
            var next = cur < 0 ? (dir > 0 ? 0 : all.length - 1)
                               : (cur + dir + all.length)
                                 % all.length
            win.focusControl(all[next])
            return
        }
        var targets = win.focusTargets()
        var i = targets.indexOf(from)
        if (i < 0) return
        var j = Math.max(0, Math.min(targets.length - 1, i + delta))
        win.focusControl(targets[j])
    }
    function focusEdge(last) {
        var targets = win.focusTargets()
        if (targets.length === 0) return
        var target = last ? targets[targets.length - 1] : targets[0]
        win.focusControl(target)
    }
    function typeAheadTo(from, text) {
        var tiles = [screenReaderTile, zoomTile, colourTile,
                     reduceMotionTile, voiceTile]
        var start = tiles.indexOf(from)
        for (var k = 1; k <= tiles.length; ++k) {
            var tile = tiles[(start + k) % tiles.length]
            if (tile.visible && tile.enabled
                    && tile.label.toLowerCase().indexOf(
                           text.toLowerCase()) === 0) {
                win.focusControl(tile); return }
        }
    }
    // batch862 F9: Reduce Flashing slows the scan cadence.
    Timer { id: scanTimer
            interval: Theme.reduceFlashing ? 3200 : 1600
            repeat: true
            running: win.open && win.switchControl
                     && !win.scanHold && !win.scanPaused
            onTriggered: win.scanStep() }
    onSwitchControlChanged: if (!switchControl) win.resetScan()
    onOpenChanged: if (!open) {
        win.resetScan()
        // batch862 F6: typed text does not persist across
        // opens (privacy / stray Speak replay).
        field.text = ""
    }
    // Height springs as rows appear (Type to speak, status,
    // shortcut checks) and under the screen cap; rects were
    // only tracked on open/close, so the bend sat at the old
    // height for the whole resize (Search/CC grammar).
    function speak() {
        // batch862 F6: empty is stated, re-entry guarded,
        // 500-char backend cap stated instead of silent cut.
        if (win.speaking) return
        if (field.text.trim() === "") {
            win.status = qsTr("Type something to speak first")
            return
        }
        win.speaking = true; speakTimer.restart()
        var ok = System.speakTyped(field.text)
        win.status = !ok
            ? qsTr("Couldn't speak — no speech tool "
                   + "(spd-say/espeak) is installed")
            : field.text.length > 500
              ? qsTr("Spoke the first 500 characters") : ""
    }
    Timer { id: speakTimer; interval: 800
            onTriggered: win.speaking = false }

    // Click-away (mac grammar): a click on the panel surface
    // outside its content closes it. Without this a mapped but
    // invisible/stuck panel had no pointer recovery at all --
    // its transparent surface swallowed icon clicks and only
    // Escape (if the surface held keys) could dismiss it
    // (Pratik Dec 20 2026). Content controls sit above (z)
    // and consume their own clicks first.
    MouseArea { anchors.fill: parent; z: -1
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                 | Qt.MiddleButton
                onClicked: ShellState.closePanel("accessibility") }
    GlassPanel { id: panel; radius: Theme.radiusControlCard
        backdropSurface: "accessibility"
        backdropAnchor: "top-right"
        swipePages: win.open
        // VM: paint opacity 1 the frame the surface maps;
        // no opacity Behavior, no scale/translate entrance
        // (software backend). Hardware keeps the fade+spring.
        opacity: Theme.softwareGlass ? 1 : (win.open ? 1 : 0)
        scale: Theme.softwareGlass || win.open ? 1 : 0.96
        transformOrigin: Qt.application.layoutDirection
                         === Qt.RightToLeft
                         ? Item.TopLeft : Item.TopRight
        transform: Translate { y: Theme.softwareGlass || win.open ? 0 : -14
            Behavior on y { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { enabled: !Theme.softwareGlass
            NumberAnimation {
            duration: win.open ? Theme.panelInMs : Theme.panelOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        anchors.fill: parent; anchors.margins: 12
        anchors.topMargin: 40 // clear the 28px menu bar
        anchors.bottomMargin: 14 // shadow falloff (batch96)
        // batch862 F3: tap on empty glass/header/help/status
        // closes (the z:-1 MouseArea only saw the margin ring;
        // the Flickable ate panel presses). TapHandler
        // coexists with flick-drag and control clicks; a tap
        // landing on a control is left to that control.
        TapHandler {
            acceptedButtons: Qt.LeftButton | Qt.RightButton
                             | Qt.MiddleButton
            onTapped: function(eventPoint) {
                var targets = win.scanTargets()
                for (var i = 0; i < targets.length; ++i) {
                    var t = targets[i]
                    var p = t.mapToItem(panel, 0, 0)
                    if (eventPoint.position.x >= p.x
                            && eventPoint.position.x < p.x + t.width
                            && eventPoint.position.y >= p.y
                            && eventPoint.position.y < p.y + t.height)
                        return
                }
                ShellState.closePanel("accessibility")
            }
        }
        Flickable { id: flick; anchors.fill: parent
            anchors.margins: 16; clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentHeight: mainCol.implicitHeight
        Column { id: mainCol
            width: flick.width; spacing: 10
            LayoutMirroring.enabled:
                Qt.application.layoutDirection === Qt.RightToLeft
            LayoutMirroring.childrenInherit: true
            Row { width: parent.width; spacing: 8
                GlassUI.GlassIcon { name: "accessibility"; width: 20
                             height: 20; color: Theme.text
                             Accessible.ignored: true
                             haloColor: win.panelHalo
                             anchors.verticalCenter:
                                 parent.verticalCenter }
                Text { text: qsTr("Accessibility"); color: Theme.text
                       style: win.panelTextStyle
                       styleColor: win.panelHalo
                       Accessible.role: Accessible.StaticText
                       Accessible.name: text
                       font.family: Theme.font
                       font.pixelSize: Theme.title2; font.bold: true
                       anchors.verticalCenter: parent.verticalCenter } }
            ToggleTile { id: screenReaderTile; width: parent.width
                onNavigate: delta => win.moveFocus(screenReaderTile, delta)
                onNavigateEdge: last => win.focusEdge(last)
                onTypeAhead: text => win.typeAheadTo(screenReaderTile, text)
                visible: win.showScreenReader
                label: qsTr("Screen reader"); subtitle: qsTr("Orca")
                icon: "sound"; on: win.screenReaderOn
                onToggled: value => {
                    if (!System.setScreenReader(value))
                        win.status = qsTr("Screen reader couldn't change "
                            + "— Orca may not be installed")
                    else win.status = ""
                    win.refreshPrefs() } }
            ToggleTile { id: zoomTile; width: parent.width
                onNavigate: delta => win.moveFocus(zoomTile, delta)
                onNavigateEdge: last => win.focusEdge(last)
                onTypeAhead: text => win.typeAheadTo(zoomTile, text)
                visible: win.showZoom
                label: qsTr("Zoom")
                subtitle: qsTr("Meta + = / Meta + −")
                icon: "expand"; on: win.zoomOn
                onToggled: value => {
                    if (!System.setZoomEffect(value))
                        win.status = qsTr("Zoom couldn't change")
                    else win.status = ""
                    win.refreshPrefs() } }
            ToggleTile { id: colourTile; width: parent.width
                onNavigate: delta => win.moveFocus(colourTile, delta)
                onNavigateEdge: last => win.focusEdge(last)
                onTypeAhead: text => win.typeAheadTo(colourTile, text)
                visible: win.showColourFilters
                label: qsTr("Colour filters")
                subtitle: qsTr("KWin colour-blindness correction")
                icon: "eye"; on: win.colourFiltersOn
                onToggled: value => {
                    if (!System.setColourFilters(value))
                        win.status = qsTr("Colour filters couldn't change")
                    else win.status = ""
                    win.refreshPrefs() } }
            ToggleTile { id: reduceMotionTile; width: parent.width
                onNavigate: delta => win.moveFocus(reduceMotionTile, delta)
                onNavigateEdge: last => win.focusEdge(last)
                onTypeAhead: text => win.typeAheadTo(reduceMotionTile, text)
                visible: win.showReduceMotion
                label: qsTr("Reduce motion")
                subtitle: qsTr("Calmer shell animations")
                icon: "focus"; on: Theme.reduceMotion
                onToggled: value => {
                    ShellPrefs.sharedSet("a11y/reduceMotion", value)
                    ShellPrefs.setString("a11y/reduce-motion",
                                         value ? "1" : "0")
                    Theme.reduceMotion = value } }
            ToggleTile { id: voiceTile; width: parent.width
                onNavigate: delta => win.moveFocus(voiceTile, delta)
                onNavigateEdge: last => win.focusEdge(last)
                onTypeAhead: text => win.typeAheadTo(voiceTile, text)
                visible: win.showVoiceControl
                label: qsTr("Voice control")
                subtitle: qsTr("Say lock, show desktop, mute, open…")
                icon: "mic"; on: win.voiceControlOn
                onToggled: value => {
                    // batch862 F2: stop capture before the
                    // pref hides the Stop row.
                    if (!value
                            && System.dictationState === "recording")
                        System.voiceControlToggle()
                    ShellPrefs.sharedSet(
                        "a11y/accessibility-voice-control", value)
                    win.refreshPrefs() } }
            Row { id: listenRow; width: parent.width; spacing: 8
                visible: (win.showVoiceControl
                    && win.voiceControlOn)
                    || System.dictationState === "recording"
                PillButton { id: listenPill
                    label: System.dictationState === "recording"
                        ? qsTr("Stop & run") : qsTr("Listen for a command")
                    checkable: true
                    checked: System.dictationState === "recording"
                    primary: true
                    onClicked: System.voiceControlToggle() }
                Text { anchors.verticalCenter: parent.verticalCenter
                    Accessible.role: Accessible.AlertMessage
                    Accessible.name: text
                    Accessible.ignored: System.dictationStatus === ""
                    width: parent.width - listenPill.width - 8
                    wrapMode: Text.WordWrap
                    text: System.dictationStatus
                    color: win.panelMuted; font.family: Theme.font
                    style: win.panelTextStyle
                    styleColor: win.panelHalo
                    font.weight: win.panelMutedWeight
                    font.pixelSize: Theme.callout } }
            Text { width: parent.width; wrapMode: Text.WordWrap
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   visible: !win.anyShortcut
                   text: qsTr("Choose shortcut features in "
                       + "Settings > Accessibility > "
                       + "Accessibility Shortcut.")
                   color: win.panelMuted; font.family: Theme.font
                   style: win.panelTextStyle
                   styleColor: win.panelHalo
                   font.weight: win.panelMutedWeight
                   font.pixelSize: Theme.callout }
            Column { width: parent.width; spacing: 8
                     visible: win.typeToSpeak
                Text { text: qsTr("Type to speak"); color: Theme.text
                       style: win.panelTextStyle
                       styleColor: win.panelHalo
                       Accessible.ignored: true // field name
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize; font.bold: true }
                Row { width: parent.width; spacing: 8
                    TextFieldLike { id: field; showIcon: false
                        proseTransforms: true // batch677 F2: prose host
                        width: parent.width - speakPill.width - 8
                        height: 40; placeholder: qsTr("Type, then Enter")
                        accessibleName: qsTr("Type to speak")
                        onAccepted: {
                            win.speak()
                            // Enter ends the scan hold (even on
                            // empty text, so the field is never a
                            // scan trap) and moves on to Speak.
                            if (win.scanHold) {
                                win.scanHold = false
                                win.scanStep() } }
                        // Leaving the field any other way (Tab,
                        // click) also ends the hold; the accepted
                        // path clears it first, so this is a
                        // no-op there.
                        onFieldFocusedChanged:
                            if (!fieldFocused && win.scanHold)
                                win.scanHold = false
                        // batch862 F5: single Esc owner in the
                        // field (Launcher grammar); the window
                        // Shortcut covers non-field focus.
                        onEscapePressed:
                            ShellState.closeTopmost()
                        // batch862 F10: horizontal wheel over
                        // the field must not page panels.
                        WheelHandler {
                            onWheel: function(event) {
                                event.accepted =
                                    Math.abs(event.angleDelta.x)
                                    > Math.abs(event.angleDelta.y)
                            }
                        } }
                    PillButton { id: speakPill; label: qsTr("Speak")
                                 primary: true
                                 enabled: field.text.trim() !== ""
                                          && !win.speaking
                                 anchors.verticalCenter:
                                     parent.verticalCenter
                                 onClicked: win.speak() } } }
            Text { width: parent.width; wrapMode: Text.WordWrap
                   Accessible.role: Accessible.AlertMessage
                   Accessible.name: text
                   visible: win.status !== ""; text: win.status
                   color: win.panelDanger; font.family: Theme.font
                   style: win.panelTextStyle
                   styleColor: win.panelHalo
                   font.weight: win.panelMutedWeight
                   font.pixelSize: Theme.callout }
            PillButton { id: settingsButton; label: qsTr("Accessibility Settings…")
                onClicked: {
                    // batch862 F10: launch first; a failed
                    // launch keeps the panel + states why.
                    if (Apps.launchExec(
                            "glass-settings --pane=Accessibility"))
                        ShellState.closePanel("accessibility")
                    else
                        win.status = qsTr(
                            "Couldn't open Accessibility Settings")
                } }
        }
        }
        GlassScrollBar { target: flick
            surfaceName: qsTr("Accessibility scroll bar")
            anchors.right: Qt.application.layoutDirection === Qt.RightToLeft ? undefined : parent.right; anchors.rightMargin: 4
            anchors.left: Qt.application.layoutDirection === Qt.RightToLeft ? parent.left : undefined; anchors.leftMargin: 4
            anchors.top: parent.top; anchors.topMargin: 16
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16 }
    }
    Shortcut { sequence: "Escape"
               enabled: win.open && !win.anyTileSpaceHeld
               onActivated: ShellState.closeTopmost() }
    // Keyboard scrolling (NC/Widgets grammar) for the capped
    // column; off while the type-to-speak field holds focus,
    // where Up/Down belong to the field.
    function scrollBy(dy) {
        var maxY = Math.max(0, flick.contentHeight - flick.height)
        flick.contentY = Math.max(0, Math.min(maxY,
                                              flick.contentY + dy))
    }
    Shortcut { sequence: "Down"
               enabled: win.open && !field.fieldFocused
                       && !win.anyTileFocused
               onActivated: win.moveFocus(1) }
    Shortcut { sequence: "Up"
               enabled: win.open && !field.fieldFocused
                       && !win.anyTileFocused
               onActivated: win.moveFocus(-1) }
    Shortcut { sequence: "PgDown"
               enabled: win.open && !field.fieldFocused
                       && !win.anyTileFocused
               onActivated: win.scrollBy(flick.height * 0.9) }
    Shortcut { sequence: "PgUp"
               enabled: win.open && !field.fieldFocused
                       && !win.anyTileFocused
               onActivated: win.scrollBy(-flick.height * 0.9) }
    Shortcut { sequence: "Home"
               enabled: win.open && !field.fieldFocused
                       && !win.anyTileFocused
               onActivated: flick.contentY = 0 }
    Shortcut { sequence: "End"
               enabled: win.open && !field.fieldFocused
                       && !win.anyTileFocused
               onActivated: win.scrollBy(flick.contentHeight) }
}
