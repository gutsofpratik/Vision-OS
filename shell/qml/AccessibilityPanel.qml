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
    property bool surfaceConfigured: false

    // Focus retry + outside-click dismiss (bug hunt Dec 22:
    // dead Vision/CC/WiFi/clock clicks): requestActivate()
    // in onVisibleChanged can fire before the layer surface
    // is mapped/exposed and KWin drops it, leaving Escape/
    // typing with the app behind. Retry on Exposed and on
    // the first swapped frames of each open (bounded).
    // Losing activation while open = outside click (mac
    // grammar): dismiss after a short delay so the menu-bar
    // click that toggles this panel -- focus loss lands
    // before its click handler -- cannot close-then-reopen.
    property int _focusRetries: 0
    // Never-activated guard (Lane A Dec 22): layer-shell
    // OnDemand activation is not guaranteed (requestActivate
    // before map is dropped; KWin may activate+deactivate on
    // the opening menubar click release). Dismissing on ANY
    // focus loss closed panels 200ms after opening -- flash/
    // not viewable, dead CC/Search/clock. Only a panel that
    // WAS active, past a 600ms open grace, can outside-click
    // dismiss; a never-activated panel closes via menubar
    // toggle, Esc, or its in-surface click-away.
    property bool _wasActive: false
    property double _openedAtMs: 0
    function _retryFocus() {
        if (!win.open || win.active || win._focusRetries >= 10)
            return
        ++win._focusRetries
        win.requestActivate()
        if (win.typeToSpeak) field.forceActiveFocus()
    }
    Timer { id: dismissTimer; interval: 200
            onTriggered: if (win.open && !win.active
                             && win._wasActive
                             && Date.now() - win._openedAtMs > 600)
                             ShellState.accessibilityOpen = false }
    Connections { target: win
        function onOpenChanged() {
            if (win.open) { win._focusRetries = 0
                                win._wasActive = win.active
                                win._openedAtMs = Date.now() }
            else dismissTimer.stop() }
        function onVisibilityChanged() {
            if (win.visibility === Window.Exposed)
                win._retryFocus() }
        function onFrameSwapped() { win._retryFocus() }
        function onActiveChanged() {
            if (win.active) { win._wasActive = true
                              dismissTimer.stop() }
            else if (win.open && win._wasActive
                     && Date.now() - win._openedAtMs > 600)
                dismissTimer.restart() } }
    visible: surfaceConfigured && (open || panel.opacity > 0.01)
    color: "transparent"; flags: Qt.FramelessWindowHint
    width: 356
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
                     Math.max(242, Screen.height - 14))
    Behavior on height { enabled: !Theme.reduceMotion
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
    readonly property int panelTextStyle: Theme.light
        ? Text.Raised : Text.Outline
    readonly property color panelHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.65)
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
    }
    // refreshPrefs streams three config files; while the
    // panel is closed that is invisible work on every shared
    // -pref change. Mark dirty, refresh once on show (the
    // onVisibleChanged below already refreshes).
    property bool prefsDirty: false
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() {
                      if (win.open) win.refreshPrefs()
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
        if (win.typeToSpeak) field.forceActiveFocus()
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
        if (win.showVoiceControl && win.voiceControlOn)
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
        win.scanIndex = (win.scanIndex + 1) % targets.length
        var target = targets[win.scanIndex]
        // Hold on the field: typing must not lose focus to the
        // next tick. Enter (field.onAccepted) or focus leaving
        // the field clears the hold.
        win.scanHold = target === field
        // Capped height: the scanned control may sit below
        // the fold; scroll it into view before focusing, or
        // switch control highlighted an invisible tile.
        var p = target.mapToItem(mainCol, 0, 0)
        var maxY = Math.max(0, flick.contentHeight - flick.height)
        if (p.y < flick.contentY)
            flick.contentY = Math.max(0, p.y - 8)
        else if (p.y + target.height
                 > flick.contentY + flick.height)
            flick.contentY = Math.min(
                maxY, p.y + target.height - flick.height + 8)
        target.forceActiveFocus()
    }
    Timer { id: scanTimer; interval: 1600; repeat: true
            running: win.open && win.switchControl
                     && !win.scanHold
            onTriggered: win.scanStep() }
    onSwitchControlChanged: if (!switchControl) {
        scanIndex = -1; scanHold = false }
    onOpenChanged: { if (!open) scanHold = false
                     win.publishRects(); win.trackRects() }
    // Height springs as rows appear (Type to speak, status,
    // shortcut checks) and under the screen cap; rects were
    // only tracked on open/close, so the bend sat at the old
    // height for the whole resize (Search/CC grammar).
    onHeightChanged: if (win.open || win.visible)
                         win.trackRects()
    // Per-rect refraction: the panel plate bends at its own edge
    // (effect reads glass-rects-accessibility.json, Clear study).
    function publishRects() {
        if (!win.open && !win.visible) return
        var p = panel.mapToItem(null, 0, 0)
        var q = panel.mapToItem(null, panel.width, panel.height)
        ShellPrefs.publishGlassRects("accessibility",
            [[p.x, p.y, q.x - p.x, q.y - p.y,
              panel.radius * (q.x - p.x) / panel.width]], win.open)
    }
    property int rectTrackTicks: 0
    function trackRects() { win.rectTrackTicks = Theme.rectTrackTicks
                             rectTimer.restart() }
    // Bounded tracking through the entrance/exit springs (see
    // Theme.rectTrackMs): rects follow the panel geometry frame
    // by frame, then the final empty publish releases identity
    // once the exit fade is actually done -- closing used to
    // drop the backdrop instantly under a still-visible panel.
    Timer { id: rectTimer; interval: Theme.rectTrackMs; repeat: true
            onTriggered: { if (win.open || win.visible)
                               win.publishRects()
                           if (--win.rectTrackTicks <= 0) { stop()
                               if (!win.open)
                                   ShellPrefs.publishGlassRects(
                                       "accessibility", []) } } }
    function speak() {
        if (field.text.trim() === "") return
        win.status = System.speakTyped(field.text) ? ""
            : "Couldn't speak — no speech tool (spd-say/espeak) "
              + "is installed"
    }

    // Click-away (mac grammar): a click on the panel surface
    // outside its content closes it. Without this a mapped but
    // invisible/stuck panel had no pointer recovery at all --
    // its transparent surface swallowed icon clicks and only
    // Escape (if the surface held keys) could dismiss it
    // (Pratik Dec 20 2026). Content controls sit above (z)
    // and consume their own clicks first.
    MouseArea { anchors.fill: parent; z: -1
                onClicked: ShellState.accessibilityOpen = false }
    GlassPanel { id: panel; radius: Theme.radiusControlCard
        backdropSurface: "accessibility"
        backdropAnchor: "top-right"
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
        anchors.fill: parent; anchors.margins: 12
        anchors.topMargin: 40 // clear the 28px menu bar
        anchors.bottomMargin: 14 // shadow falloff (batch96)
        Flickable { id: flick; anchors.fill: parent
            anchors.margins: 16; clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentHeight: mainCol.implicitHeight
        Column { id: mainCol
            width: flick.width; spacing: 10
            Row { width: parent.width; spacing: 8
                GlassUI.GlassIcon { name: "accessibility"; width: 20
                             height: 20; color: Theme.text
                             haloColor: win.panelHalo
                             anchors.verticalCenter:
                                 parent.verticalCenter }
                Text { text: "Accessibility"; color: Theme.text
                       style: win.panelTextStyle
                       styleColor: win.panelHalo
                       Accessible.role: Accessible.StaticText
                       Accessible.name: text
                       font.family: Theme.font
                       font.pixelSize: Theme.title2; font.bold: true
                       anchors.verticalCenter: parent.verticalCenter } }
            ToggleTile { id: screenReaderTile; width: parent.width
                visible: win.showScreenReader
                label: "Screen reader"; subtitle: "Orca"
                icon: "sound"; on: win.screenReaderOn
                onToggled: value => {
                    if (!System.setScreenReader(value))
                        win.status = "Screen reader couldn't change "
                            + "— Orca may not be installed"
                    else win.status = ""
                    win.refreshPrefs() } }
            ToggleTile { id: zoomTile; width: parent.width
                visible: win.showZoom
                label: "Zoom"
                subtitle: "Meta + = / Meta + −"
                icon: "expand"; on: win.zoomOn
                onToggled: value => {
                    if (!System.setZoomEffect(value))
                        win.status = "Zoom couldn't change"
                    else win.status = ""
                    win.refreshPrefs() } }
            ToggleTile { id: colourTile; width: parent.width
                visible: win.showColourFilters
                label: "Colour filters"
                subtitle: "KWin colour-blindness correction"
                icon: "eye"; on: win.colourFiltersOn
                onToggled: value => {
                    if (!System.setColourFilters(value))
                        win.status = "Colour filters couldn't change"
                    else win.status = ""
                    win.refreshPrefs() } }
            ToggleTile { id: reduceMotionTile; width: parent.width
                visible: win.showReduceMotion
                label: "Reduce motion"
                subtitle: "Calmer shell animations"
                icon: "focus"; on: Theme.reduceMotion
                onToggled: value => {
                    ShellPrefs.sharedSet("a11y/reduceMotion", value)
                    ShellPrefs.setString("a11y/reduce-motion",
                                         value ? "1" : "0")
                    Theme.reduceMotion = value } }
            ToggleTile { id: voiceTile; width: parent.width
                visible: win.showVoiceControl
                label: "Voice control"
                subtitle: "Say lock, show desktop, mute, open…"
                icon: "sound"; on: win.voiceControlOn
                onToggled: value => {
                    ShellPrefs.sharedSet(
                        "a11y/accessibility-voice-control", value)
                    win.refreshPrefs() } }
            Row { width: parent.width; spacing: 8
                visible: win.showVoiceControl
                    && win.voiceControlOn
                PillButton { id: listenPill
                    label: System.dictationState === "recording"
                        ? "Stop & run" : "Listen for a command"
                    primary: true
                    onClicked: System.voiceControlToggle() }
                Text { anchors.verticalCenter: parent.verticalCenter
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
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
                   visible: !win.anyShortcut && !win.typeToSpeak
                   text: "Choose shortcut features in Settings "
                       + "> Accessibility > Accessibility Shortcut."
                   color: win.panelMuted; font.family: Theme.font
                   style: win.panelTextStyle
                   styleColor: win.panelHalo
                   font.weight: win.panelMutedWeight
                   font.pixelSize: Theme.callout }
            Column { width: parent.width; spacing: 8
                     visible: win.typeToSpeak
                Text { text: "Type to speak"; color: Theme.text
                       style: win.panelTextStyle
                       styleColor: win.panelHalo
                       Accessible.ignored: true // field name
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize; font.bold: true }
                Row { width: parent.width; spacing: 8
                    TextFieldLike { id: field; showIcon: false
                        width: parent.width - speakPill.width - 8
                        height: 40; placeholder: "Type, then Enter"
                        accessibleName: "Type to speak"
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
                                win.scanHold = false }
                    PillButton { id: speakPill; label: "Speak"
                                 primary: true
                                 anchors.verticalCenter:
                                     parent.verticalCenter
                                 onClicked: win.speak() } } }
            Text { width: parent.width; wrapMode: Text.WordWrap
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   visible: win.status !== ""; text: win.status
                   color: Theme.danger; font.family: Theme.font
                   style: win.panelTextStyle
                   styleColor: win.panelHalo
                   font.weight: win.panelMutedWeight
                   font.pixelSize: Theme.callout }
            PillButton { id: settingsButton; label: "Accessibility Settings…"
                onClicked: {
                    ShellState.accessibilityOpen = false
                    Apps.launchExec(
                        "glass-settings --pane=Accessibility") } }
        }
        }
        GlassScrollBar { target: flick
            anchors.right: parent.right; anchors.rightMargin: 4
            anchors.top: parent.top; anchors.topMargin: 16
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16 }
    }
    Shortcut { sequence: "Escape"; enabled: win.open
               onActivated: ShellState.accessibilityOpen = false }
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
               onActivated: win.scrollBy(56) }
    Shortcut { sequence: "Up"
               enabled: win.open && !field.fieldFocused
               onActivated: win.scrollBy(-56) }
    Shortcut { sequence: "PgDown"
               enabled: win.open && !field.fieldFocused
               onActivated: win.scrollBy(flick.height * 0.9) }
    Shortcut { sequence: "PgUp"
               enabled: win.open && !field.fieldFocused
               onActivated: win.scrollBy(-flick.height * 0.9) }
    Shortcut { sequence: "Home"
               enabled: win.open && !field.fieldFocused
               onActivated: flick.contentY = 0 }
    Shortcut { sequence: "End"
               enabled: win.open && !field.fieldFocused
               onActivated: win.scrollBy(flick.contentHeight) }
}
