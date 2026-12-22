// NO pragma ComponentBehavior: Bound here (hover segfault class,
// GlassSegmented Dec 20; Search click crashed whole shell in VMware).
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Widgets panel: clock, calendar, weather, battery. Edit mode (Edit
// pill or long-press a card) drag-reorders via the grip, removes via
// the minus badge / Remove pill, and resizes; order, removal and size
// persist via QSettings (ShellPrefs). Honest data only: weather
// reads glass-weather's saved snapshot (selected place, labelled
// with its updated stamp, never presented as live) and says so
// when no place/forecast exists yet; battery appears only when the
// machine actually has one, otherwise the card says that too.
Window {
    id: win
    objectName: "widgets"
    // Settings ▸ Desktop & Dock ▸ Show widgets on Desktop (shared
    // customize/*): off means the panel does not open. Widget layout
    // itself (hide/reorder/resize) persists below via ShellPrefs.
    property bool enabledPref: true
    // Settings > Desktop & Dock > Dim widgets on desktop:
    // Always dims, Never doesn't, Automatically dims until the
    // pointer is over the panel.
    property string dimMode: "Automatically"
    property bool panelHovered: false
    readonly property real dimOpacity:
        win.dimMode === "Always" ? 0.55
        : win.dimMode === "Never" ? 1
        : win.panelHovered || win.editing ? 1 : 0.7
    property bool open: ShellState.widgetsOpen && win.enabledPref
    function refreshPrefs() {
        var v = ShellPrefs.sharedGet(
            "customize/desktop-dock-show-widgets-on-desktop", "")
        win.enabledPref = v === "" || v === undefined || v === null
            ? true : (v === true || v === "true" || v === 1 || v === "1")
        if (!win.enabledPref) ShellState.widgetsOpen = false
        var dim = String(ShellPrefs.sharedGet(
            "customize/desktop-dock-dim-widgets-on-desktop",
            "Automatically"))
        win.dimMode = ["Always", "Never"].indexOf(dim) >= 0
            ? dim : "Automatically"
    }
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() { win.refreshPrefs() } }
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
    }
    Timer { id: dismissTimer; interval: 200
            onTriggered: if (win.open && !win.active
                             && win._wasActive
                             && Date.now() - win._openedAtMs > 600)
                             ShellState.widgetsOpen = false }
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
    width: 372
    // Cap by screen (NC grammar): fixed 720 overflowed
    // short displays (800p VM) past the Dock.
    height: Math.min(720, Math.max(240, Screen.height - 48))
    property bool editing: false
    onEditingChanged: win.refreshLayoutCaches()
    // Floating text layer (batch42, carried from batch38):
    // the panel plate is transparent (Clear), so the editing
    // "Removed widgets" header, removed-row titles and the
    // empty-state line sit bare on the wallpaper -- Dark
    // muted white 0.72 read near-invisible white-on-pale
    // over the study wallpaper's lavender band, same class
    // NC fixed in batch38/41. Same recipe: Dark muted ink
    // white 0.88 + Text.Outline black 0.8 + DemiBold on the
    // small lines; Light keeps dark muted ink + Raised
    // white halo + regular weight. No scrim/slab, Clear/
    // Tinted untouched.
    // Batch51: the in-card small lines are the same class --
    // card is Theme.card (white 0.07 Dark) + one Theme.glass
    // veil (dark 0.30 Clear), so clock date, weekday letters,
    // weather condition/hi-lo/empty, battery-empty and the
    // editing card title sat muted white 0.72 no halo washed
    // over the pale lavender band in Dark (batch42 fixed only
    // the floating editing layer). Same float recipe below;
    // calendar day numerals keep their ink, halo only (today
    // white-on-danger unchanged).
    readonly property int floatTextStyle: Theme.light
        ? Text.Raised : Text.Outline
    readonly property color floatHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.8)
    readonly property color floatMuted: Theme.increaseContrast
        || Theme.light ? Theme.muted : Qt.rgba(1, 1, 1, 0.88)
    readonly property int floatWeight: Theme.light
        ? Font.Normal : Font.DemiBold
    // Layout changes recreate card delegates (array model), so
    // a keyboard-activated grip would lose focus on every move:
    // remember which widget's grip to refocus on recreation.
    property string pendingGripFocus: ""
    property var layout: []
    property string clockText: ""
    property string dateText: ""
    property var calendarCells: []
    property var cellBuffer: []
    property string calendarDayKey: ""
    property string monthText: ""
    property var weather: ({})
    // Derived weather strings computed once per snapshot, not
    // per binding evaluation (icon/temp/hi/lo were re-derived
    // in the card, its Accessible name and description).
    property string weatherIconName: "cloud"
    property string weatherTempText: "—"
    property string weatherHiText: "—"
    property string weatherLoText: "—"
    function weatherTemp(c) {
        if (c === undefined || c === null) return "—"
        return Math.round(win.weather.fahrenheit
                          ? c * 9 / 5 + 32 : c) + "°"
    }
    function refreshWeather() {
        win.weather = System.weatherWidget()
        var c = String(win.weather.condition || "").toLowerCase()
        win.weatherIconName =
            c.indexOf("thunder") >= 0 || c.indexOf("storm") >= 0
                ? "storm"
            : c.indexOf("snow") >= 0 || c.indexOf("sleet") >= 0
                ? "snow"
            : c.indexOf("rain") >= 0 || c.indexOf("drizzle") >= 0
              || c.indexOf("shower") >= 0 ? "rain"
            : c.indexOf("fog") >= 0 || c.indexOf("mist") >= 0
                ? "fog"
            : c.indexOf("cloud") >= 0 || c.indexOf("overcast") >= 0
                ? "cloud"
            : c.indexOf("clear") >= 0 || c.indexOf("sun") >= 0
                ? "sun" : "cloud"
        win.weatherTempText = win.weatherTemp(win.weather.temp)
        win.weatherHiText = win.weatherTemp(win.weather.hi)
        win.weatherLoText = win.weatherTemp(win.weather.lo)
    }
    onOpenChanged: { if (win.open) { win.refreshClock()
                                     win.refreshWeather() }
                     win.publishRects(); win.trackRects() }

    // Per-card refraction: publish floating card rects so the
    // effect bends at each card edge, not the window edge
    // (effect reads glass-rects-widgets.json, Clear study).
    function publishRects() {
        if (!win.open && !win.visible) return
        var out = Theme.glassRects(panel, 22)
        ShellPrefs.publishGlassRects("widgets", out, win.open)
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
                                       "widgets", []) } } }

    function defaults() {
        return [{ id: "clock", title: "Clock", visible: true, large: false },
                { id: "calendar", title: "Calendar", visible: true, large: false },
                { id: "weather", title: "Weather", visible: true, large: false },
                { id: "battery", title: "Battery", visible: true, large: false }]
    }
    function loadLayout() {
        var known = win.defaults(), byId = {}, i
        for (i = 0; i < known.length; ++i) byId[known[i].id] = known[i]
        var out = []
        try {
            var saved = JSON.parse(ShellPrefs.getString("widgets/layout", "[]"))
            for (i = 0; i < saved.length; ++i) {
                var base = byId[saved[i].id]
                if (!base) continue
                out.push({ id: base.id, title: base.title,
                           visible: saved[i].visible !== false,
                           large: saved[i].large === true })
                delete byId[base.id]
            }
        } catch (e) { out = [] }
        for (i = 0; i < known.length; ++i)
            if (byId[known[i].id]) out.push(known[i])
        win.layout = out
        win.refreshLayoutCaches()
    }
    // shown()/hidden() were filter() allocations on every
    // call -- slotY/drag/preview call them per card per drag
    // tick, and the Repeater model got a fresh array (delegate
    // recreation) whenever a binding re-evaluated. Cache both
    // lists; they only change when the layout does.
    property var shownCache: []
    property var hiddenCache: []
    function refreshLayoutCaches() {
        // Batch111: assigning a fresh array here recreated
        // every card delegate on each Edit/Done toggle
        // (onEditingChanged), so edit chrome popped in one
        // frame and focus/jiggle phase reset. Keep the
        // cached identity when the contents are unchanged;
        // only a real layout change (add/remove/resize/
        // reorder, battery card entering in edit mode)
        // replaces the model.
        var nextShown = win.layout.filter(
            function(w) { return w.visible
                && (w.id !== "battery" || System.battery >= 0
                    || win.editing) })
        var nextHidden = win.layout.filter(
            function(w) { return !w.visible })
        function sameList(a, b) {
            if (a.length !== b.length) return false
            for (var i = 0; i < a.length; i++)
                if (a[i].id !== b[i].id
                        || !!a[i].large !== !!b[i].large
                        || !!a[i].visible !== !!b[i].visible)
                    return false
            return true }
        if (!sameList(win.shownCache, nextShown))
            win.shownCache = nextShown
        if (!sameList(win.hiddenCache, nextHidden))
            win.hiddenCache = nextHidden
    }
    function saveLayout() {
        ShellPrefs.setString("widgets/layout", JSON.stringify(win.layout))
        win.layout = win.layout.slice() // re-trigger bindings after mutation
        win.refreshLayoutCaches()
    }
    function shown() { return win.shownCache }
    function hidden() { return win.hiddenCache }
    // FLIP: layout changes recreate/reuse delegates at their new
    // slots; capture old slot Ys, offset cards by the delta, then
    // clear the offsets so the y Behavior springs them home instead
    // of snapping (remove/add/resize/reorder all animate).
    property var flipOffsets: ({})
    property var flipOverride: null
    Timer { id: flipTimer; interval: 80
            onTriggered: win.flipOffsets = ({}) }
    function captureFlip() {
        var map = {}, list = win.shown(), ys = win.slotYs()
        for (var i = 0; i < list.length; ++i)
            map[list[i].id] = ys[i]
        return map
    }
    function applyFlip(before) {
        var list = win.shown(), out = {}, ys = win.slotYs()
        for (var i = 0; i < list.length; ++i) {
            var id = list[i].id
            if (before[id] === undefined) continue
            var dy = before[id] - ys[i]
            if (win.flipOverride && win.flipOverride.id === id)
                dy = win.flipOverride.dy
            if (dy !== 0) out[id] = dy
        }
        win.flipOverride = null
        win.flipOffsets = out
        if (Object.keys(out).length > 0) flipTimer.restart()
        // FLIP springs move every card; rects track them home.
        if (win.open) win.trackRects()
    }
    function mutate(id, fn) {
        var before = win.captureFlip()
        for (var i = 0; i < win.layout.length; ++i)
            if (win.layout[i].id === id) { fn(win.layout[i], i); break }
        win.saveLayout()
        win.applyFlip(before)
    }
    function move(id, dir) {
        // Swap with the next *shown* neighbour: swapping with a hidden
        // widget in between changed nothing on screen.
        var list = win.shown(), at = -1
        for (var i = 0; i < list.length; ++i)
            if (list[i].id === id) { at = i; break }
        var to = at + dir
        if (at < 0 || to < 0 || to >= list.length) return
        win.reorderShown(at, to)
    }
    // Reorder the shown widgets; hidden ones keep their layout slots.
    // Persists via saveLayout (QSettings), like hide/resize.
    function reorderShown(from, to) {
        var shownEntries = win.shown()
        if (from < 0 || to < 0 || from >= shownEntries.length
                || to >= shownEntries.length || from === to) return
        var before = win.captureFlip()
        var moved = shownEntries.splice(from, 1)[0]
        shownEntries.splice(to, 0, moved)
        var next = 0
        for (var i = 0; i < win.layout.length; ++i)
            if (win.layout[i].visible)
                win.layout[i] = shownEntries[next++]
        win.saveLayout()
        win.applyFlip(before)
    }
    // Drag reorder (edit mode, grip handle): the model only changes
    // on release -- mutating it mid-drag would recreate the delegate
    // being dragged (array model). During the drag the other cards
    // spring aside as a preview (previewShift), then one persisted
    // reorderShown() commits the drop.
    property string dragId: ""
    property int dragFrom: -1
    property int dragTarget: -1
    property real dragOffsetY: 0
    property real dragHeight: 0
    // Cards that already played their entry stagger; layout changes
    // recreate delegates, and replaying the stagger on every
    // reorder/remove reads as a jump.
    property var enteredIds: ({})
    function slotHeight(w) {
        return win.cardHeight(w) // edit must not jump layout
    }
    function slotY(index) {
        var list = win.shown(), y = 0
        for (var i = 0; i < index && i < list.length; ++i)
            y += win.slotHeight(list[i]) + 10
        return y
    }
    // Every slot top in one pass. slotY(i) inside a loop over
    // the cards re-walked the column per card (drag ticks,
    // FLIP capture/apply): O(n^2) string-compare heights for
    // geometry that is a single prefix sum. ys[length] is the
    // column bottom + spacing, matching slotY(length).
    function slotYs() {
        var list = win.shown(), ys = [], y = 0
        for (var i = 0; i < list.length; ++i) {
            ys.push(y)
            y += win.slotHeight(list[i]) + 10
        }
        ys.push(y)
        return ys
    }
    function dragTargetFor(offsetY, ys) {
        var list = win.shown()
        var centre = ys[win.dragFrom] + offsetY + win.dragHeight / 2
        var target = win.dragFrom
        for (var i = 0; i < list.length; ++i) {
            if (i === win.dragFrom) continue
            var mid = ys[i] + win.slotHeight(list[i]) / 2
            if (i > win.dragFrom && centre > mid) target = i
            if (i < win.dragFrom && centre < mid) { target = i; break }
        }
        return target
    }
    function previewShift(index) {
        if (win.dragId === "" || index === win.dragFrom) return 0
        var step = win.dragHeight + 10
        if (win.dragTarget > win.dragFrom
                && index > win.dragFrom && index <= win.dragTarget)
            return -step
        if (win.dragTarget < win.dragFrom
                && index >= win.dragTarget && index < win.dragFrom)
            return step
        return 0
    }
    function beginDrag(id, index, height) {
        win.dragId = id; win.dragFrom = index; win.dragTarget = index
        win.dragOffsetY = 0; win.dragHeight = height
    }
    function updateDrag(offsetY) {
        // Keep the dragged card inside the column. One slotYs
        // pass per pointer tick instead of four slotY walks
        // plus dragTargetFor's per-card walks.
        var ys = win.slotYs()
        var total = ys[ys.length - 1] - 10
        var min = -ys[win.dragFrom]
        var max = total - win.dragHeight - ys[win.dragFrom]
        win.dragOffsetY = Math.max(min, Math.min(max, offsetY))
        win.dragTarget = win.dragTargetFor(win.dragOffsetY, ys)
    }
    function endDrag(commit) {
        var from = win.dragFrom, to = win.dragTarget
        if (commit && from >= 0 && to >= 0 && from !== to) {
            // FLIP from where the pointer actually left the card,
            // not from its old slot.
            var ys = win.slotYs()
            var newY = to > from
                ? ys[to + 1] - 10 - win.dragHeight
                : ys[to]
            win.flipOverride = {
                id: win.dragId,
                dy: ys[from] + win.dragOffsetY - newY }
        }
        win.dragId = ""; win.dragFrom = -1; win.dragTarget = -1
        win.dragOffsetY = 0
        if (commit) win.reorderShown(from, to)
        else win.flipOverride = null
    }
    function cardHeight(w) {
        if (w.id === "calendar") return w.large ? 308 : 252
        if (w.id === "weather") return w.large ? 132 : 104
        if (w.id === "clock") return w.large ? 156 : 118
        return w.large ? 140 : 98
    }
    function refreshClock() {
        var now = new Date()
        win.clockText = Qt.formatDateTime(now, "h:mm AP")
        // Calendar grid only changes at midnight; rebuilding the
        // cell array on every tick recreated ~42 delegates in
        // the open panel for identical content.
        var dayKey = now.getFullYear() + "-" + now.getMonth()
            + "-" + now.getDate()
        if (dayKey === win.calendarDayKey) return
        win.calendarDayKey = dayKey
        win.dateText = Qt.formatDateTime(now, "dddd, d MMMM yyyy")
        win.monthText = Qt.formatDateTime(now, "MMMM yyyy")
        var first = new Date(now.getFullYear(), now.getMonth(), 1)
        var days = new Date(now.getFullYear(), now.getMonth() + 1, 0).getDate()
        // Build into a var property: local [] of objects makes qmllint
        // infer void* (push warning) and index-assignment segfaults
        // qmlcachegen on Qt 6.4. Property var pushes cleanly.
        win.cellBuffer = []
        var i
        for (i = 0; i < first.getDay(); ++i)
            win.cellBuffer.push({ day: 0, today: false, weekend: false })
        for (i = 1; i <= days; ++i) {
            var dow = (first.getDay() + i - 1) % 7
            win.cellBuffer.push({ day: i, today: i === now.getDate(),
                                  weekend: dow === 0 || dow === 6 })
        }
        win.calendarCells = win.cellBuffer
    }
    Component.onCompleted: { win.refreshPrefs(); win.loadLayout()
                             win.refreshClock(); win.refreshWeather() }
    // Minute-aligned (clock text flips per minute; weather is
    // stamp-cached in C++): was a 10 s poll, 6x the wakeups.
    Timer { interval: 1000; running: win.open; repeat: true
            onTriggered: { win.refreshClock(); win.refreshWeather()
                           var now = new Date()
                           interval = 60000
                               - (now.getSeconds() * 1000
                                  + now.getMilliseconds()) + 50 } }

    // No outer container/title (mac grammar): cards float on
    // wallpaper like CC pills; Edit Widgets pill at the bottom.
    // Click-away (mac grammar): a click on the panel surface
    // outside its content closes it. Without this a mapped but
    // invisible/stuck panel had no pointer recovery at all --
    // its transparent surface swallowed icon clicks and only
    // Escape (if the surface held keys) could dismiss it
    // (Pratik Dec 20 2026). Content controls sit above (z)
    // and consume their own clicks first.
    MouseArea { anchors.fill: parent; z: -1
                onClicked: ShellState.widgetsOpen = false }
    GlassPanel { id: panel; radius: Theme.radiusControlCard
        color: "transparent"; borderColor: "transparent"
        shadow: false; material: false
        swipePages: win.open
        opacity: win.open ? win.dimOpacity : 0
        HoverHandler { onHoveredChanged: win.panelHovered = hovered }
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
            damping: Theme.springDamping; epsilon: 0.002 } } anchors.fill: parent; anchors.margins: 12
        anchors.topMargin: 40 // clear the 28px menu bar
        Column { anchors.fill: parent; anchors.margins: 16; spacing: 10
            Item { width: parent.width; height: parent.height - 44
                Flickable { id: flick; anchors.fill: parent; clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    contentHeight: widgetCol.implicitHeight
                    interactive: win.dragId === ""
                    Column { id: widgetCol; width: flick.width; spacing: 10
                        leftPadding: 6; rightPadding: 6; topPadding: 6
                        Repeater { model: win.shown()
                            // Slot stays in the Column; the card inside
                            // offsets for drag/preview (see beginDrag).
                            Item { id: slot; required property var modelData
                                required property int index
                                width: widgetCol.width - 12
                                height: win.slotHeight(slot.modelData)
                                Behavior on height { enabled: !Theme.reduceMotion
                                    SpringAnimation {
                                    spring: Theme.springPanel
                                    damping: Theme.springDamping
                                    epsilon: 0.1 } }
                                z: win.dragId === slot.modelData.id ? 2 : 0
                            Rectangle { id: card; property bool glassPill: true
                                readonly property var modelData: slot.modelData
                                readonly property int index: slot.index
                                anchors.left: parent.left
                                anchors.right: parent.right
                                height: slot.height
                                y: win.dragId === card.modelData.id
                                   ? win.dragOffsetY
                                   : (win.flipOffsets[card.modelData.id]
                                      || win.previewShift(card.index))
                                Behavior on y { enabled:
                                    win.dragId !== card.modelData.id
                                    && !Theme.reduceMotion
                                    SpringAnimation {
                                        spring: Theme.springPanel
                                        damping: Theme.springDamping
                                        epsilon: 0.1 } }
                                scale: win.dragId === card.modelData.id
                                       ? 1.02 : 1.0
                                // Edit-mode jiggle (mac grammar),
                                // phase-offset per card, still while
                                // dragging or under Reduce Motion.
                                rotation: jiggle.angle
                                QtObject { id: jiggle; property real angle: 0 }
                                SequentialAnimation {
                                    running: win.editing
                                             && win.dragId !== card.modelData.id
                                             && !Theme.reduceMotion
                                    loops: Animation.Infinite
                                    PauseAnimation { duration:
                                        (card.index % 4) * 60 }
                                    NumberAnimation { target: jiggle
                                        property: "angle"; to: -0.55
                                        duration: Theme.jiggleMs
                                        easing.type: Easing.InOutSine }
                                    NumberAnimation { target: jiggle
                                        property: "angle"; to: 0.55
                                        duration: Theme.jiggleMs * 2
                                        easing.type: Easing.InOutSine }
                                    NumberAnimation { target: jiggle
                                        property: "angle"; to: 0
                                        duration: Theme.jiggleMs
                                        easing.type: Easing.InOutSine }
                                    onRunningChanged: if (!running)
                                                          jiggle.angle = 0 }
                                Behavior on scale { enabled: !Theme.reduceMotion
                                    SpringAnimation {
                                    spring: Theme.springSnap
                                    damping: Theme.springDamping
                                    epsilon: 0.002 } }
                                property real entered:
                                    win.enteredIds[card.modelData.id] ? 1 : 0
                                opacity: entered
                                transform: Translate {
                                    y: (1 - card.entered) * 12 }
                                SequentialAnimation {
                                    PauseAnimation {
                                        duration: Theme.reduceMotion ? 0
                                            : Math.min(card.index, 6) * Theme.cascadeStepMs }
                                    NumberAnimation { target: card
                                        property: "entered"; from: 0; to: 1
                                        duration: Theme.reduceMotion ? 0 : 160
                                        easing.type: Easing.OutQuint }
                                    running: card.entered < 1 }
                                Component.onCompleted:
                                    win.enteredIds[card.modelData.id] = true
                                radius: 22; color: Theme.card
                                // Batch86: widget cards float on
                                // wallpaper (no outer container)
                                // but cast no shadow -- flat
                                // pasted-on in both modes, same
                                // unwired pieceShadow class as
                                // the NC mini-cards (video
                                // f-0060/f-0090 floating pieces
                                // cast a soft underside shadow).
                                // Three layers clipped below the
                                // card edge (batch85 recipe); the
                                // shadow rides drag/jiggle/enter
                                // with the card, interior never
                                // greyed.
                                Item { z: -1; clip: true
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.bottom
                                    height: Theme.pieceShadowOffsetY + 4
                                    Repeater {
                                        model: Theme.pieceShadowOpacities
                                        Rectangle {
                                            required property var modelData
                                            required property int index
                                            readonly property int _inset:
                                                [10, 6, 2][index]
                                            x: _inset
                                            width: parent.width
                                                   - _inset * 2
                                            height: card.height
                                            y: -card.height
                                               + [6, 4, 2][index]
                                            radius: Math.max(0,
                                                card.radius - _inset)
                                            color: Theme.pieceShadow
                                            opacity: modelData } } }
                                GlassBackdrop { anchors.fill: parent
                                    visible: !Theme.reduceTransparency
                                    surface: "widgets"
                                    anchorKind: "top-right"
                                    radius: 22 }
                                Rectangle { anchors.fill: parent
                                    radius: 22
                                    visible: !Theme.reduceTransparency
                                    color: Theme.glass }
                                GlassEdge { anchors.fill: parent; radius: 22 }
                                border.width: card.activeFocus ? 1 : 1
                                border.color: card.activeFocus
                                              ? Theme.focusRing
                                              : win.dragId === card.modelData.id
                                                ? Theme.accent
                                                : Theme.hairline
                                // Long-press enters edit mode (mac jiggle
                                // entry); drag/remove live there.
                                // The weather card is the panel's one
                                // click-to-open card and was mouse-only
                                // despite its Accessible.Button role:
                                // Tab-focusable under Keyboard
                                // navigation (not while editing, where
                                // the mouse route is off too and the
                                // pill buttons own the keys), Space/
                                // Return/keypad-Enter and Accessible
                                // press open Weather. Guarded on the
                                // card's own activeFocus so a focused
                                // edit pill inside cannot double-fire.
                                activeFocusOnTab:
                                    card.modelData.id === "weather"
                                    && !win.editing
                                    && Theme.keyboardNavigation
                                function activate() {
                                    if (card.modelData.id === "weather"
                                            && !win.editing)
                                        Apps.launchExec("glass-weather")
                                }
                                // Dwell control (Theme, live): the
                                // weather card was the panel's one
                                // click-to-open card Dwell could not
                                // reach. Resting 1.2 s opens Weather
                                // through the same activate() as
                                // click/keys/Accessible press; moving
                                // >8px restarts, leaving cancels, once
                                // per entry. Other cards stay inert
                                // under dwell (their only mouse route
                                // is long-press-to-edit, and resting
                                // to read the clock must not jiggle).
                                // Guards stop a pause outliving the
                                // panel / edit mode / lock.
                                property real dwellProgress: 0
                                property bool dwellDone: false
                                property real dwellX: 0
                                property real dwellY: 0
                                NumberAnimation { id: cardDwellAnim
                                    target: card
                                    property: "dwellProgress"
                                    from: 0; to: 1; duration: Theme.dwellMs
                                    onFinished: { card.dwellDone = true
                                        if (Theme.dwellControl
                                                && win.open
                                                && !win.editing
                                                && !ShellState.locked)
                                            card.activate() } }
                                function dwellStart(x, y) {
                                    card.dwellX = x; card.dwellY = y
                                    if (Theme.dwellControl
                                            && !card.dwellDone
                                            && card.modelData.id
                                               === "weather")
                                        cardDwellAnim.restart()
                                }
                                function dwellCancel() {
                                    cardDwellAnim.stop()
                                    card.dwellProgress = 0
                                    card.dwellDone = false
                                }
                                Rectangle { height: 2; radius: 1; z: 2
                                    color: Theme.accent
                                    anchors.left: parent.left
                                    anchors.leftMargin: 18
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 7
                                    width: (parent.width - 36)
                                           * card.dwellProgress
                                    visible: card.dwellProgress > 0
                                             && !card.dwellDone }
                                Accessible.onPressAction: card.activate()
                                Keys.onSpacePressed: event => {
                                    if (card.activeFocus) {
                                        card.activate()
                                        event.accepted = true } }
                                Keys.onReturnPressed: event => {
                                    if (card.activeFocus) {
                                        card.activate()
                                        event.accepted = true } }
                                Keys.onEnterPressed: event => { // keypad
                                    if (card.activeFocus) {
                                        card.activate()
                                        event.accepted = true } }
                                MouseArea { anchors.fill: parent; z: -1
                                    enabled: !win.editing
                                    hoverEnabled: true
                                    onEntered: card.dwellStart(
                                        mouseX, mouseY)
                                    onExited: card.dwellCancel()
                                    onPositionChanged: mouse => {
                                        if (Math.abs(mouse.x
                                                     - card.dwellX) > 8
                                                || Math.abs(mouse.y
                                                     - card.dwellY) > 8)
                                            card.dwellStart(mouse.x,
                                                            mouse.y) }
                                    onPressAndHold: win.editing = true
                                    onClicked: card.activate() }
                                Accessible.role: card.modelData.id
                                                 === "weather"
                                                 ? Accessible.Button
                                                 : Accessible.Pane
                                Accessible.name: card.modelData.id
                                                 === "weather"
                                    ? (!!win.weather.available
                                       ? "Weather, " + win.weather.name
                                         + ", " + win.weatherTempText
                                         + ", " + win.weather.condition
                                         + ". Open Weather"
                                       : "Weather. Open Weather to add a place")
                                    : card.modelData.title
                                Accessible.description:
                                    card.modelData.id === "clock"
                                    ? win.clockText + ", "
                                      + win.dateText
                                    : card.modelData.id === "calendar"
                                    ? win.monthText + ". Today is "
                                      + win.dateText
                                    : card.modelData.id === "battery"
                                    ? (System.battery >= 0
                                       ? System.battery
                                         + " percent"
                                       : "No battery")
                                    : card.modelData.id === "weather"
                                      && !!win.weather.available
                                    ? ("High " + win.weatherHiText
                                       + ", low " + win.weatherLoText
                                       + (win.weather.updated
                                          ? ", as of "
                                            + win.weather.updated
                                          : ""))
                                    : ""
                                Column { anchors.fill: parent; anchors.margins: 14
                                         spacing: 4
                                    Text { visible: win.editing
                                           text: card.modelData.title; color: win.floatMuted
                                           style: win.floatTextStyle
                                           styleColor: win.floatHalo
                                           Accessible.ignored: true
                                           font.family: Theme.font; font.pixelSize: Theme.subhead
                                           font.bold: true }
                                    // Clock
                                    Text { visible: card.modelData.id === "clock"
                                           text: win.clockText;
                                           Accessible.ignored: true
                                           color: Theme.text
                                           font.family: Theme.font; font.weight: Font.Medium
                                           font.pixelSize: card.modelData.large ? 52 : 38 }
                                    Text { visible: card.modelData.id === "clock"
                                           text: win.dateText;
                                           Accessible.ignored: true
                                           color: win.floatMuted
                                           style: win.floatTextStyle
                                           styleColor: win.floatHalo
                                           font.weight: win.floatWeight
                                           font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                    // Calendar
                                    Text { visible: card.modelData.id === "calendar"
                                           text: win.monthText;
                                           Accessible.ignored: true
                                           color: Theme.text
                                           font.family: Theme.font; font.pixelSize: 14
                                           font.bold: true }
                                    Grid { visible: card.modelData.id === "calendar"
                                           anchors.horizontalCenter: parent.horizontalCenter
                                           columns: 7; spacing: 6
                                           Repeater { model: ["S","M","T","W","T","F","S"]
                                               Text { required property string modelData
                                                   width: 30;
                                           Accessible.ignored: true
                                                   horizontalAlignment: Text.AlignHCenter
                                                   text: modelData; color: win.floatMuted
                                                   style: win.floatTextStyle
                                                   styleColor: win.floatHalo
                                                   font.weight: win.floatWeight
                                                   font.family: Theme.font; font.pixelSize: Theme.subhead } }
                                           Repeater { model: win.calendarCells
                                               Rectangle { id: cell
                                                   required property var modelData
                                                   width: 30; height: 30; radius: 15
                                                   color: cell.modelData.today ? Theme.danger
                                                                          : "transparent"
                                                   Text { anchors.centerIn: parent
                                                       Accessible.ignored: true
                                                       text: cell.modelData.day > 0
                                                             ? cell.modelData.day : ""
                                                       color: cell.modelData.today ? "white"
                                                            : cell.modelData.weekend ? Theme.danger
                                                            : Theme.text
                                                       style: cell.modelData.today
                                                           ? Text.Normal : win.floatTextStyle
                                                       styleColor: win.floatHalo
                                                       font.family: Theme.font; font.pixelSize: Theme.callout
                                                       font.bold: cell.modelData.today } } } }
                                    // Weather: glass-weather's saved
                                    // snapshot, labelled as-of; no
                                    // snapshot = honest empty state.
                                    Row { visible: card.modelData.id === "weather"
                                                   && !!win.weather.available
                                          spacing: 10
                                        GlassUI.GlassIcon { Accessible.ignored: true
                                               anchors.verticalCenter: parent.verticalCenter
                                               name: win.weatherIconName
                                               width: 30; height: 30
                                               color: Theme.text }
                                        Text { Accessible.ignored: true
                                               text: win.weatherTempText
                                               color: Theme.text
                                               font.family: Theme.font
                                               font.weight: Font.Light
                                               font.pixelSize: card.modelData.large
                                                   ? 40 : 30 }
                                        Column { anchors.verticalCenter:
                                                     parent.verticalCenter
                                                 spacing: 1
                                            Text { Accessible.ignored: true
                                                   text: win.weather.name || ""
                                                   color: Theme.text
                                                   font.family: Theme.font
                                                   font.bold: true
                                                   font.pixelSize: Theme.fontSize
                                                   elide: Text.ElideRight
                                                   width: 180 }
                                            Text { Accessible.ignored: true
                                                   text: win.weather.condition || ""
                                                   color: win.floatMuted
                                                   style: win.floatTextStyle
                                                   styleColor: win.floatHalo
                                                   font.weight: win.floatWeight
                                                   font.family: Theme.font
                                                   font.pixelSize: Theme.callout
                                                   elide: Text.ElideRight
                                                   width: 180 } } }
                                    Text { visible: card.modelData.id === "weather"
                                                   && !!win.weather.available
                                                   && card.modelData.large
                                           Accessible.ignored: true
                                           width: parent.width
                                           elide: Text.ElideRight
                                           text: "H:" + win.weatherHiText
                                               + "  L:" + win.weatherLoText
                                               + (win.weather.updated
                                                  ? "  ·  as of "
                                                    + win.weather.updated
                                                  : "")
                                           color: win.floatMuted
                                           style: win.floatTextStyle
                                           styleColor: win.floatHalo
                                           font.weight: win.floatWeight
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead }
                                    GlassUI.GlassIcon { visible: card.modelData.id === "weather"
                                                   && !!!win.weather.available
                                           name: "cloud"; width: 30; height: 30
                                           haloColor: win.floatHalo
                                           color: win.floatMuted }
                                    Text { visible: card.modelData.id === "weather"
                                                   && !!!win.weather.available
                                           Accessible.ignored: true
                                           width: parent.width; wrapMode: Text.Wrap
                                           text: win.weather.hasPlace
                                               ? "No forecast saved yet — open Weather to fetch one."
                                               : "Open Weather to add a place."
                                           color: win.floatMuted; font.family: Theme.font
                                           style: win.floatTextStyle
                                           styleColor: win.floatHalo
                                           font.weight: win.floatWeight
                                           font.pixelSize: Theme.callout }
                                    // Battery: only real readings; battery < 0 means no
                                    // Battery supply was found/readable, never a
                                    // fabricated "Mains power / plugged in" claim.
                                    Text { visible: card.modelData.id === "battery"
                                           Accessible.ignored: true
                                           text: System.battery >= 0
                                                 ? System.battery + "%" : "No battery"
                                           color: Theme.text; font.family: Theme.font
                                           font.bold: true
                                           font.pixelSize: card.modelData.large ? 40 : 30 }
                                    Rectangle { visible: card.modelData.id === "battery"
                                                           && System.battery >= 0
                                                width: parent.width; height: 8; radius: 4
                                                color: Theme.off
                                        Rectangle { height: parent.height
                                                    radius: Math.min(4, width / 2)
                                                    color: System.battery <= 20
                                                           ? Theme.danger
                                                           : Theme.accent
                                                    width: parent.width
                                                           * Math.max(0, System.battery) / 100
                                                    Behavior on width {
                                                        enabled: !Theme.reduceMotion
                                                        SpringAnimation {
                                                            spring: Theme.springPanel
                                                            damping: Theme.springDamping
                                                            epsilon: 0.1 } } } }
                                    Text { visible: card.modelData.id === "battery"
                                                   && System.battery < 0
                                           Accessible.ignored: true
                                           width: parent.width; wrapMode: Text.Wrap
                                           text: "No battery found."
                                           color: win.floatMuted; font.family: Theme.font
                                           style: win.floatTextStyle
                                           styleColor: win.floatHalo
                                           font.weight: win.floatWeight
                                           font.pixelSize: Theme.callout }
                                }
                                // Remove badge (edit mode): removes the
                                // widget from the panel, persisted;
                                // re-add from "Removed widgets" below.
                                Rectangle { id: removeBadge
                                    // Batch111: fade/scale in/out
                                    // like CC edit badges
                                    // (batch109), no one-frame
                                    // pop on Edit/Done; clicks/
                                    // tab gated to editing so
                                    // the exit fade is inert.
                                    visible: opacity > 0.01
                                    // Enter driver, not a plain
                                    // editing binding: entering
                                    // edit mode can recreate
                                    // every delegate (the
                                    // battery card joins shown()
                                    // only while editing on a
                                    // battery-less machine), so
                                    // the fade must also run
                                    // from creation.
                                    property real enter: 0
                                    opacity: enter
                                    scale: Theme.reduceMotion
                                        ? 1 : 0.6 + 0.4 * enter
                                    transformOrigin: Item.Center
                                    Behavior on enter {
                                        NumberAnimation {
                                            duration: win.editing
                                                ? Theme.popInMs
                                                : Theme.popOutMs
                                            easing.type:
                                                Easing.OutQuint } }
                                    Component.onCompleted:
                                        enter = win.editing ? 1 : 0
                                    Connections { target: win
                                        function onEditingChanged() {
                                            removeBadge.enter =
                                                win.editing ? 1 : 0 } }
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.leftMargin: -6
                                    anchors.topMargin: -6
                                    width: 22; height: 22; radius: 11
                                    color: Theme.glassStrong
                                    border.color: removeBadge.activeFocus
                                                  ? Theme.focusRing
                                                  : Theme.hairline
                                    border.width: removeBadge.activeFocus
                                                  ? 1 : 1
                                    activeFocusOnTab:
                                        Theme.keyboardNavigation
                                        && win.editing
                                    function activate() {
                                        if (!win.editing) return
                                        win.mutate(card.modelData.id,
                                            function(w) {
                                                w.visible = false })
                                        // The card (and this badge)
                                        // is recreated away; land
                                        // focus on Edit/Done instead
                                        // of stranding it.
                                        Qt.callLater(function() {
                                            editPill.forceActiveFocus()
                                        }) }
                                    Accessible.role: Accessible.Button
                                    Accessible.name: "Remove "
                                                     + card.modelData.title
                                    Accessible.onPressAction:
                                        removeBadge.activate()
                                    Keys.onSpacePressed:
                                        removeBadge.activate()
                                    Keys.onReturnPressed:
                                        removeBadge.activate()
                                    Keys.onEnterPressed:
                                        removeBadge.activate() // keypad
                                    // Batch60: same floating badge
                                    // class as CC minus/check --
                                    // glyph half over raw wallpaper,
                                    // halo per float recipe.
                                    GlassUI.GlassIcon { anchors.centerIn: parent
                                        name: "minus"; width: 12; height: 12
                                        haloColor: win.floatHalo
                                        color: Theme.text }
                                    MouseArea { anchors.fill: parent
                                        anchors.margins: -6
                                        enabled: win.editing
                                        onClicked:
                                            removeBadge.activate() } }
                                // Drag grip (edit mode): drag vertically
                                // to reorder; drop persists the layout.
                                Item { id: grip
                                    // Batch111: same fade/scale
                                    // as the remove badge.
                                    visible: opacity > 0.01
                                    // Enter driver, not a plain
                                    // editing binding: entering
                                    // edit mode can recreate
                                    // every delegate (the
                                    // battery card joins shown()
                                    // only while editing on a
                                    // battery-less machine), so
                                    // the fade must also run
                                    // from creation.
                                    property real enter: 0
                                    opacity: enter
                                    scale: Theme.reduceMotion
                                        ? 1 : 0.6 + 0.4 * enter
                                    transformOrigin: Item.Center
                                    Behavior on enter {
                                        NumberAnimation {
                                            duration: win.editing
                                                ? Theme.popInMs
                                                : Theme.popOutMs
                                            easing.type:
                                                Easing.OutQuint } }
                                    Connections { target: win
                                        function onEditingChanged() {
                                            grip.enter =
                                                win.editing ? 1 : 0 } }
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.rightMargin: 8
                                    anchors.topMargin: 8
                                    width: 34; height: 26
                                    activeFocusOnTab:
                                        Theme.keyboardNavigation
                                        && win.editing
                                    // Keyboard/Accessible press cannot
                                    // drag: it moves the widget one
                                    // slot down (a no-op at the end);
                                    // the Up/Down pills move either
                                    // way. Ring drawn as an outline
                                    // since the grip has no plate.
                                    function activate() {
                                        if (!win.editing) return
                                        if (card.index
                                                >= win.shown().length - 1)
                                            return // already last
                                        win.pendingGripFocus =
                                            card.modelData.id
                                        win.move(card.modelData.id, 1) }
                                    Component.onCompleted: {
                                        grip.enter =
                                            win.editing ? 1 : 0
                                        if (win.pendingGripFocus
                                                === card.modelData.id) {
                                            win.pendingGripFocus = ""
                                            grip.forceActiveFocus() } }
                                    Accessible.role: Accessible.Button
                                    Accessible.name: "Drag to reorder "
                                                     + card.modelData.title
                                    Accessible.description:
                                        "Press to move down. "
                                        + "Up and Down buttons "
                                        + "also reorder."
                                    Accessible.onPressAction:
                                        grip.activate()
                                    Keys.onSpacePressed: grip.activate()
                                    Keys.onReturnPressed: grip.activate()
                                    Keys.onEnterPressed:
                                        grip.activate() // keypad
                                    Rectangle { anchors.fill: parent
                                        radius: Theme.radiusSmall; color: "transparent"
                                        border.color: Theme.focusRing
                                        border.width: Theme.focusBorderWidth
                                        visible: grip.activeFocus }
                                    Column { anchors.centerIn: parent
                                             spacing: 3
                                        Repeater { model: 3
                                            Rectangle { width: 16; height: 2
                                                radius: 1
                                                color: win.floatMuted } } }
                                    MouseArea { id: gripArea
                                        anchors.fill: parent
                                        anchors.margins: -6
                                        enabled: win.editing
                                        preventStealing: true
                                        cursorShape: Qt.SizeVerCursor
                                        property real startY: 0
                                        onPressed: mouse => {
                                            gripArea.startY =
                                                gripArea.mapToItem(
                                                    null, mouse.x,
                                                    mouse.y).y
                                            win.beginDrag(
                                                card.modelData.id,
                                                card.index, slot.height) }
                                        onPositionChanged: mouse => {
                                            if (!gripArea.pressed) return
                                            win.updateDrag(
                                                gripArea.mapToItem(
                                                    null, mouse.x,
                                                    mouse.y).y
                                                - gripArea.startY) }
                                        onReleased: win.endDrag(true)
                                        onCanceled: win.endDrag(false) } }
                            } } }
                        Text { visible: win.editing && win.hidden().length > 0
                               Accessible.role: Accessible.StaticText
                               Accessible.name: text
                               text: "Removed widgets"; color: win.floatMuted
                               style: win.floatTextStyle
                               styleColor: win.floatHalo
                               font.family: Theme.font; font.pixelSize: Theme.callout
                               font.bold: true }
                        Repeater { model: win.editing ? win.hidden() : []
                            Row { id: hiddenRow; required property var modelData
                                width: widgetCol.width - 12; spacing: 8
                                Text { text: hiddenRow.modelData.title; color: Theme.text
                                       style: win.floatTextStyle
                                       styleColor: win.floatHalo
                                       width: parent.width - 70
                                       font.family: Theme.font; font.pixelSize: Theme.fontSize
                                       font.weight: win.floatWeight }
                                // Floating compact (NC group Clear
                                // recipe): the Add pill sits on
                                // wallpaper, not in a card -- the
                                // in-card wash read white-on-pale
                                // in Dark (batch42 proof).
                                PillButton { label: "Add"
                                    floating: true; compact: true
                                    backdropSurface: "widgets"
                                    accessibleName: "Add "
                                        + hiddenRow.modelData.title
                                    onClicked: win.mutate(hiddenRow.modelData.id,
                                        function(w) { w.visible = true }) } } }
                        Text { visible: win.shown().length === 0 && !win.editing
                               Accessible.role: Accessible.StaticText
                               Accessible.name: text
                               text: "All widgets are removed. Tap Edit to add them back."
                               color: win.floatMuted; font.family: Theme.font
                               style: win.floatTextStyle
                               styleColor: win.floatHalo
                               font.weight: win.floatWeight
                               font.pixelSize: Theme.callout; wrapMode: Text.Wrap
                               width: widgetCol.width - 12 }
                    }
                }
                GlassScrollBar { target: flick
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom }
            }
            // Floating pill on the wallpaper (no plate under
            // it): the old hand-rolled Theme.card + muted
            // label read white-on-pale in Dark (batch37).
            // PillButton floating = CC Edit Controls recipe.
            PillButton { id: editPill
                anchors.horizontalCenter: parent.horizontalCenter
                floating: true; backdropSurface: "widgets"
                label: win.editing ? "Done" : "Edit Widgets"
                accessibleName: win.editing
                                ? "Done editing widgets"
                                : "Edit Widgets"
                onClicked: win.editing = !win.editing }
        }
    }
    Shortcut { sequence: "Escape"; enabled: win.open
               onActivated: {
                   // Innermost first: cancel drag, then leave edit
                   // mode, only then close the panel (mac grammar --
                   // Esc used to close straight out of jiggle mode).
                   if (win.dragId !== "") win.endDrag(false)
                   else if (win.editing) win.editing = false
                   else ShellState.widgetsOpen = false } }
    // Keyboard scrolling (same grammar as Notification
    // Centre): the panel holds focus while open, but only
    // Escape worked and a long widget list was mouse-only.
    // Off while editing, where keys belong to the jiggle mode.
    function scrollBy(dy) {
        var maxY = Math.max(0, flick.contentHeight - flick.height)
        flick.contentY = Math.max(0, Math.min(maxY,
                                              flick.contentY + dy))
    }
    Shortcut { sequence: "Down"; enabled: win.open && !win.editing
               onActivated: win.scrollBy(56) }
    Shortcut { sequence: "Up"; enabled: win.open && !win.editing
               onActivated: win.scrollBy(-56) }
    Shortcut { sequence: "PgDown"; enabled: win.open && !win.editing
               onActivated: win.scrollBy(flick.height * 0.9) }
    Shortcut { sequence: "PgUp"; enabled: win.open && !win.editing
               onActivated: win.scrollBy(-flick.height * 0.9) }
    Shortcut { sequence: "Home"; enabled: win.open && !win.editing
               onActivated: flick.contentY = 0 }
    Shortcut { sequence: "End"; enabled: win.open && !win.editing
               onActivated: win.scrollBy(flick.contentHeight) }
    onVisibleChanged: {
        if (visible) { win.requestActivate(); win.enteredIds = ({})
                       win.refreshClock(); System.refreshBatteryOnly() }
        else { win.editing = false; win.endDrag(false) }
    }
}
