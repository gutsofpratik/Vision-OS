// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap): on Qt 6.4 a Loader cannot instantiate ANY bound
// sourceComponent -- "Cannot instantiate bound component outside
// its creation context", item stays null. Under Bound the whole menu surface
// (panel, rows, submenu, click-away catcher)
// silently never existed. Unbound, Loader captures of root.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint calls
// unqualified without Bound, so silence only that check.
// qmllint disable unqualified
import QtQuick
import QtQuick.Window
// Glass context / pull-down menu, macOS-first (Pratik Dec 23:
// right-click menu read stock/default, not Mac premium): the
// panel is the shared GlassPanel frost + hairline, no
// painted rim/sheen, no drop shadow
// (Dec 24) -- never a flat rectangle with hard offset shadows.
// One hover pill per panel fades in and snaps row to row
// (instant tracking, Dec 20), separators align to the label
// column, shortcut tails are quiet subhead. Translucent glass panel,
// hairline, 13px rows, accent hover, danger rows red, checkmarks and
// shortcut hints right-aligned, separators, disabled rows dimmed with
// optional why-disabled tooltip text. Keyboard: Up/Down/Home/End,
// Enter/Space activate, Esc dismisses; type-select jumps by first letter.
// Submenus (mac grammar: Open With >, Sort By >): an entry may carry
// submenu: [entries...] and gets a trailing chevron instead of a
// shortcut. Hover (instant open; close keeps diagonal grace) or Right/Enter/click opens the
// nested panel beside the parent (flipped left near the window edge);
// Left/Esc closes the submenu first, Up/Down/Home/End/type-select then
// navigate inside it, Enter/click on a leaf fires triggered with
// index = the top-level row and id = the leaf's id. The parent stays
// open until a leaf fires, Esc at top level, or an outside click.
// One submenu level: a submenu entry's own submenu is not opened.
// Usage:
//   GlassContextMenu { id: menu; model: [
//       { label: "Open", id: "open", shortcut: "Return" },
//       { label: "Sort By", id: "sort", submenu: [
//           { label: "Name", id: "sort:name", checked: true },
//           { label: "Size", id: "sort:size" } ] },
//       { separator: true },
//       { label: "Move to Trash", id: "trash", danger: true } ]
//       onTriggered: (index, id) => ... }
//   menu.openAt(x, y)   // window coordinates; clamped inside the window
// Motion: `shown` drives fade+scale from the clamped corner nearest the
// anchor point (fadeMs OutCubic); `visible` outlives the exit fade so
// closing animates too, and open/close interrupt each other cleanly.
// Original component, no Apple/Microsoft assets.
Item {
    id: root
    // Each entry: { label, id?, icon?, glyph?, shortcut?, danger?, enabled?,
    //               checked?, separator?, why?, submenu? }
    // (icon = GlassIcon name, drawn leading glyph on EVERY row --
    // round2 2:22/round1 7:52; glyph = text fallback; rows with
    // neither get a blank glyph column. why =
    // why-disabled explanation)
    // batch905 (security): row label/glyph/tail come from
    // callers -- e.g. Files Open With submenu label is the
    // .desktop Name= verbatim (openwith.cpp -> openWithApps).
    // Every Text sink in this file is PlainText so AutoText
    // never parses an <img src=...> label and fetches a
    // loopback/LAN URL merely because a menu opens.
    property var model: []
    property int currentIndex: -1
    readonly property color panelColor: Theme.menuGlass
    property int minWidth: 0 // popup buttons: menu at least field-wide
    readonly property bool shown: _shown
    property bool _shown: false
    signal triggered(int index, string id)
    signal dismissed()
    visible: root._shown || exitHold.running
    anchors.fill: parent
    z: 20000
    // F7/F8 (batch1067): RTL mirrors geometry/chevron/arrows
    // below; the surface announces as a menu, not a plain item.
    readonly property bool _rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    Accessible.role: Accessible.PopupMenu
    // F5: real text measurement (CJK/emoji/caps under-measured
    // by char counts and elided despite room).
    TextMetrics { id: labelMetrics
        font.family: Theme.font; font.pixelSize: Theme.fontSize }
    TextMetrics { id: tailMetrics
        font.family: Theme.font; font.pixelSize: Theme.subhead
        font.letterSpacing: 0.3 }

    readonly property int rowHeight: Theme.menuRow
    // Label column x shared by every row (was a hasGlyph ternary
    // re-evaluated in each row's x + width bindings).
    // Check column collapses when nothing is checked (no dead
    // gutter); glyph column adds its 28 when present.
    // Glyph column only when a row actually carries a glyph:
    // plain menus (video sort/group f-0254) are checkmark +
    // label, no dot column.
    readonly property int _labelX: (root._metrics.hasChecked ? 26 : 12)
                                   + (root._metrics.hasGlyph ? 28 : 0)
    // Width/height/glyph-column in ONE model walk, cached until the
    // model itself is replaced: three readonly bindings used to
    // re-loop the model independently on every model change.
    property var _metrics: root._computeMetrics()
    Component.onCompleted: root._metrics = root._computeMetrics()
    onModelChanged: {
        root._metrics = root._computeMetrics()
        if (root._subParent >= 0) root.closeSubmenu()
        root._typeBuffer = ""
        // F10 revalidate: highlight must not point past the new
        // end / at a separator / at a disabled row, and panel
        // geometry reclamps to the new size.
        if (root.currentIndex >= 0
                && !root.entryEnabled(root.currentIndex))
            root.currentIndex = -1
        if (root._shown) root._reclampPanel()
    }
    onWidthChanged: if (root._shown) root._reclampPanel()
    onHeightChanged: if (root._shown) root._reclampPanel()
    function _reclampPanel() {
        const rw = root.width > 0 ? root.width
                 : (Window.window ? Window.window.width : 0)
        const rh = root.height > 0 ? root.height
                 : (Window.window ? Window.window.height : 0)
        if (rw > 0) root._panelX = Math.max(4, Math.min(
            root._panelX, Math.max(4, rw - root._panelWidth - 4)))
        if (rh > 0) root._panelY = Math.max(4, Math.min(
            root._panelY, Math.max(4, rh - root._panelHeight - 4)))
    }
    // F4: never wider/taller than the window (8px margins);
    // a <368px window used to spill panel+tail past the edge.
    readonly property int _panelWidth: root.width > 8
        ? Math.min(root.menuWidth, root.width - 8) : root.menuWidth
    readonly property int _panelHeight: root.height > 8
        ? Math.min(root.menuHeight, root.height - 8) : root.menuHeight
    readonly property int _subPanelWidth: root.width > 8
        ? Math.min(root._subMetrics.width, root.width - 8)
        : root._subMetrics.width
    readonly property int _subPanelHeight: root.height > 8
        ? Math.min(root._subMetrics.height, root.height - 8)
        : root._subMetrics.height
    // F10 type-select buffer (timed, normalised).
    property string _typeBuffer: ""
    property real _typeAt: 0
    function _normType(t) {
        return String(t).trim().toLowerCase()
            .normalize("NFD").replace(/[\u0300-\u036f]/g, "")
            .replace(/^[^a-z0-9]+/, "")
    }
    function _triggerId(entries, metrics, i) {
        const e = entries[i]
        if (e.id !== undefined) return String(e.id)
        // F5: duplicate id-less labels trigger distinguishably.
        return metrics.displays && metrics.displays[i]
            ? metrics.displays[i] : String(e.label)
    }
    function _rowAt(entries, y) {
        let acc = 0
        for (let i = 0; i < entries.length; ++i) {
            const h = (entries[i] && entries[i].separator)
                ? 9 : root.rowHeight
            if (y >= acc && y < acc + h) return i
            acc += h
        }
        return -1
    }
    readonly property bool hasGlyph: root._metrics.hasGlyph
    readonly property int menuWidth: root._metrics.width
    readonly property int menuHeight: root._metrics.height
    // entries/minW default to the top-level model; the submenu panel
    // measures its own entries through the same walk.
    function _computeMetrics(entries, minW) {
        const model = entries !== undefined ? entries : root.model
        const floorW = minW !== undefined ? minW : root.minWidth
        // ONE walk (was two: glyph scan + measure). The glyph
        // column (28) is added once to the widest row at the end --
        // max(need + 28) over rows equals max(need) + 28.
        // Check column (26) + optional glyph column + label +
        // optional shortcut/why column + right padding. The old
        // 190+glyph floor made a 6-item mode menu 218px wide in a
        // 268px Calculator window (reference menu is ~60% of it).
        let glyph = false, labelled = false, checked = false
        let w = 0, h = 12
        // Glyph/checked first (batch377): measuring with the
        // flags-so-far under-sized rows before the first
        // checked/glyph entry, eliding submenu labels.
        for (let i = 0; i < model.length; ++i) {
            const e = model[i]
            if (!e) continue
            if (e.glyph || e.icon) glyph = true
            if (e.checked) checked = true
        }
        // Type-select first letters cached in the same walk: the
        // key handler used to charAt+toLowerCase every label on
        // every keystroke.
        const firsts = [], norms = [], displays = []
        const seen = {}
        let hasEnabled = false
        for (let i = 0; i < model.length; ++i) {
            const e = model[i]
            h += (e && e.separator) ? 9 : root.rowHeight
            if (!e || e.separator || !e.label) continue
            labelled = true
            if (e.enabled !== false) hasEnabled = true
            const label = String(e.label)
            norms[i] = root._normType(label)
            firsts[i] = norms[i].charAt(0)
            // F5 duplicate labels display (and trigger) as (2)/(3).
            seen[label] = (seen[label] || 0) + 1
            displays[i] = seen[label] > 1
                ? label + " (" + seen[label] + ")" : label
            labelMetrics.text = displays[i]
            let need = (checked ? 26 : 12)
                     + labelMetrics.advanceWidth + 16
            // Submenu rows trade the shortcut tail for the chevron.
            // Measure the PAINTED tail: why when disabled, else
            // shortcut (a long why used to be measured as the
            // short shortcut and clipped).
            const hasSub = !!(e.submenu && e.submenu.length)
            const tail = hasSub ? ""
                       : (e.enabled === false && e.why !== undefined
                          ? String(e.why)
                       : (e.enabled !== false
                          && e.shortcut !== undefined
                          ? String(e.shortcut) : ""))
            if (tail.length) {
                tailMetrics.text = tail
                need += Math.min(tailMetrics.advanceWidth, 140) + 20
            } else if (hasSub) need += 22 // chevron + right margin
            if (need > w) w = need
        }
        if (glyph) w += 28 // leading-glyph column, when present
        // 150 floor applies AFTER the glyph column (as before):
        // adding 28 to the floored width widened short menus.
        w = Math.max(150, floorW, w)
        return { hasGlyph: glyph, hasChecked: checked,
                 hasEnabled: hasEnabled, labelled: labelled,
                 width: Math.min(Math.ceil(w), Math.max(368, floorW)),
                 height: h, firsts: firsts, norms: norms,
                 displays: displays }
    }
    // Panel geometry lives on root so the panel tree itself can be
    // Loader-built on first open (below) and destroyed after exit.
    property real _panelX: 0
    property real _panelY: 0
    property int _panelOrigin: Item.TopLeft
    // Never drive a Loader from the opacity of its own item. Unloading
    // during a property notification caused a binding loop on dismissal.
    Timer {
        id: exitHold
        interval: (Theme.reduceMotion ? Theme.reduceMotionFadeMs : Theme.menuOutMs) + 16
    }
    on_ShownChanged: {
        if (root._shown) exitHold.stop()
        else exitHold.restart()
    }

    // initialIndex (batch1182): popup buttons pass the checked
    // row so it starts highlighted; context menus keep -1.
    function openAt(x, y, initialIndex) {
        // F6: macOS never presents an empty / separators-only /
        // all-disabled menu (blank panel, no reachable row).
        if (!root._metrics.hasEnabled) return
        // root may not be laid out yet when opened from
        // Component.onCompleted (width 0 clamps every menu to x=4);
        // fall back to the window size, which is already known.
        const rw = root.width > 0 ? root.width
                 : (Window.window ? Window.window.width : 0)
        const rh = root.height > 0 ? root.height
                 : (Window.window ? Window.window.height : 0)
        const mw = root._panelWidth, mh = root._panelHeight
        root._panelX = Math.max(4, Math.min(x, rw - mw - 4))
        root._panelY = Math.max(4, Math.min(y, rh - mh - 4))
        // Scale out of the corner nearest the requested anchor point.
        const right = x > root._panelX + mw / 2
        const bottom = y > root._panelY + mh / 2
        root._panelOrigin = bottom
            ? (right ? Item.BottomRight : Item.BottomLeft)
            : (right ? Item.TopRight : Item.TopLeft)
        root.currentIndex = initialIndex !== undefined
                            && root.entryEnabled(initialIndex)
                            ? initialIndex : -1
        root._typeBuffer = ""
        root._spaceArmed = false
        root.closeSubmenu()
        root._shown = true
        root.forceActiveFocus()
    }
    function close() {
        root._spaceArmed = false
        if (root._shown) {
            root.closeSubmenu()
            root._shown = false; root.dismissed()
        }
    }
    // AT description (batch377 F3): explicit description,
    // shortcut, why-disabled, destructive, submenu -- the
    // visible tail/danger paint alone told AT nothing.
    function _atDescription(e, hasSub) {
        if (!e || e.separator) return ""
        const parts = []
        if (e.description) parts.push(String(e.description))
        if (hasSub) parts.push(qsTr("Has submenu"))
        if (e.shortcut) parts.push(String(e.shortcut))
        if (e.enabled === false)
            parts.push(e.why ? String(e.why) : qsTr("Disabled"))
        if (e.danger) parts.push(qsTr("Destructive"))
        return parts.join(", ")
    }
    function entryEnabled(i) {
        const e = root.model[i]
        return !!e && !e.separator && e.enabled !== false
    }
    function move(dir) {
        const m = root.model, len = m.length
        let i = root.currentIndex
        for (let n = 0; n < len; ++n) {
            i = (i + dir + len) % len
            const e = m[i]
            if (e && !e.separator && e.enabled !== false) {
                root.currentIndex = i; return
            }
        }
    }
    function activate(i) {
        if (!root._shown || !root.entryEnabled(i)) return
        // Enter/Space/Accessible-press on a submenu row opens it
        // (mac), it never fires triggered for the parent entry.
        if (root.hasSubmenu(i)) {
            root.currentIndex = i
            root.openSubmenu(i, true)
            root._inSub = true
            return
        }
        const e = root.model[i]
        root.closeSubmenu()
        root._shown = false
        root.triggered(i, root._triggerId(root.model, root._metrics, i))
    }

    // ---- Submenu (one level; see header) ----
    // _subModel/_subMetrics/geometry survive closeSubmenu so the
    // exit fade still has rows to fade; only _subParent gates shown.
    property int _subParent: -1 // model index whose submenu is open
    property int _subIndex: -1  // highlight inside the submenu
    property bool _inSub: false // keyboard/mouse focus is in submenu
    property var _subModel: []
    property var _subMetrics: root._computeMetrics([], 0)
    readonly property int _subLabelX:
        (root._subMetrics.hasChecked ? 26 : 12)
        + (root._subMetrics.hasGlyph ? 28 : 0)
    property real _subX: 0
    property real _subY: 0
    property int _subOrigin: Item.TopLeft
    // Hover intent: >=0 open that row's submenu, -2 close the open
    // one, -1 nothing pending. The delay lets the pointer travel
    // diagonally into the submenu across sibling rows.
    property int _pendingSub: -1
    Timer {
        id: subHoverTimer
        interval: 180
        onTriggered: {
            const p = root._pendingSub
            root._pendingSub = -1
            if (!root._shown) return
            if (p >= 0) root.openSubmenu(p, false)
            else if (p === -2) root.closeSubmenu()
        }
    }
    function hasSubmenu(i) {
        const e = root.model[i]
        return !!e && !e.separator && !!(e.submenu && e.submenu.length)
    }
    function _rowOffset(entries, i) {
        let y = 0
        for (let n = 0; n < i; ++n)
            y += (entries[n] && entries[n].separator) ? 9 : root.rowHeight
        return y
    }
    function openSubmenu(i, selectFirst) {
        if (!root._shown || !root.entryEnabled(i) || !root.hasSubmenu(i))
            return
        root._pendingSub = -1; subHoverTimer.stop()
        const entries = root.model[i].submenu
        const subMetrics = root._computeMetrics(entries, 0)
        if (!subMetrics.hasEnabled) return // F6, as openAt
        root._subModel = entries
        root._subMetrics = subMetrics
        const rw = root.width > 0 ? root.width
                 : (Window.window ? Window.window.width : 0)
        const rh = root.height > 0 ? root.height
                 : (Window.window ? Window.window.height : 0)
        const sw = root._subPanelWidth, sh = root._subPanelHeight
        // Beside the parent, overlapping its hairline by 6; flip to
        // the left when the right side would leave the window.
        // F7: submenu opens toward the reading direction.
        let x = root._rtl ? root._panelX - sw + 6
                          : root._panelX + root._panelWidth - 6
        let flipped = root._rtl
        if (!root._rtl && x + sw > rw - 4) {
            x = root._panelX - sw + 6; flipped = true
        } else if (root._rtl && x < 4) {
            x = root._panelX + root._panelWidth - 6; flipped = false
        }
        root._subX = Math.max(4, Math.min(x, Math.max(4, rw - sw - 4)))
        // First submenu row aligns with the parent row (both panels
        // carry the same 6px content margin, hence rowTop - 6).
        const scrollY = menuLoader.item ? menuLoader.item.parentScrollY : 0
        const rowTop = root._panelY + 6
                     + root._rowOffset(root.model, i) - scrollY
        root._subY = Math.max(4, Math.min(rowTop - 6,
                                          Math.max(4, rh - sh - 4)))
        root._subOrigin = flipped ? Item.TopRight : Item.TopLeft
        root._subParent = i
        root._subIndex = -1
        if (selectFirst) root.moveSub(1)
    }
    function closeSubmenu() {
        root._pendingSub = -1; subHoverTimer.stop()
        root._subParent = -1; root._subIndex = -1; root._inSub = false
    }
    function moveSub(dir) {
        const m = root._subModel, len = m.length
        let i = root._subIndex
        for (let n = 0; n < len; ++n) {
            i = (i + dir + len) % len
            const e = m[i]
            if (e && !e.separator && e.enabled !== false) {
                root._subIndex = i; return
            }
        }
    }
    // F3: PageUp/PageDown page by the visible row count.
    function page(dir, inSub) {
        const ph = inSub ? root._subPanelHeight : root._panelHeight
        const visible = Math.max(1,
            Math.floor((ph - 12) / root.rowHeight))
        for (let n = 0; n < visible; ++n) {
            if (inSub) root.moveSub(dir)
            else { root.move(dir); root.syncSubAfterParentNav() }
        }
    }
    function activateSub(j) {
        if (!root._shown || root._subParent < 0) return
        const e = root._subModel[j]
        if (!e || e.separator || e.enabled === false) return
        const parent = root._subParent
        root.closeSubmenu()
        root._shown = false
        root.triggered(parent, root._triggerId(
            root._subModel, root._subMetrics, j))
    }
    // Keyboard moved the parent highlight while a submenu is open:
    // follow it (switch submenu / close on a leaf), mac-style.
    function syncSubAfterParentNav() {
        if (root._subParent < 0
                || root.currentIndex === root._subParent) return
        if (root.hasSubmenu(root.currentIndex))
            root.openSubmenu(root.currentIndex, false)
        else
            root.closeSubmenu()
    }
    function hoverParent(i) {
        if (!root._shown) return
        root.currentIndex = i
        root._inSub = false
        if (i === root._subParent) {
            root._pendingSub = -1; subHoverTimer.stop()
        } else if (root.hasSubmenu(i)) {
            // Open instantly on hover (Pratik Dec 20 delay lane);
            // only closing keeps the diagonal-travel grace below.
            root.openSubmenu(i, false)
        } else if (root._subParent >= 0) {
            root._pendingSub = -2; subHoverTimer.restart()
        } else {
            root._pendingSub = -1; subHoverTimer.stop()
        }
    }
    function clickParent(i) {
        if (!root._shown) return
        if (root.hasSubmenu(i) && root.entryEnabled(i)) {
            root.currentIndex = i
            root.openSubmenu(i, false)
            root._inSub = false
        } else {
            root.activate(i)
        }
    }
    function hoverSub(j) {
        if (!root._shown || root._subParent < 0) return
        root._pendingSub = -1; subHoverTimer.stop()
        root._inSub = true
        root._subIndex = j
    }

    focus: root._shown
    // One key handler (was six): Space must be claimed here before
    // the type-select branch below sees its " " text. With a submenu
    // open and focus inside it (_inSub), navigation/type-select act
    // on the submenu; Esc/Left close the submenu before the parent.
    // Space arms on press, fires on release (batch377 F4, mac
    // button grammar); Esc or navigation cancels the arm.
    property bool _spaceArmed: false
    property int _spaceIndex: -1
    property bool _spaceInSub: false
    onCurrentIndexChanged: if (root._spaceArmed && !root._spaceInSub
                               && root.currentIndex !== root._spaceIndex)
                               root._spaceArmed = false
    on_SubIndexChanged: if (root._spaceArmed && root._spaceInSub
                            && root._subIndex !== root._spaceIndex)
                            root._spaceArmed = false
    // Escape belongs to the open menu before app-level shortcuts.
    Keys.onShortcutOverride: event => {
        if (root._shown && event.key === Qt.Key_Escape) event.accepted = true
    }
    Keys.onPressed: event => {
        const inSub = root._inSub && root._subParent >= 0
        // Ctrl/Alt/Meta chords are inert (batch377 F2): only
        // Shift may ride along, for type-select capitals.
        const modified = (event.modifiers
            & (Qt.ControlModifier | Qt.AltModifier
               | Qt.MetaModifier)) !== 0
        if (event.key === Qt.Key_Escape) {
            if (root._spaceArmed) root._spaceArmed = false
            else if (root._subParent >= 0) root.closeSubmenu()
            else root.close()
            event.accepted = true
        } else if (modified) {
            event.accepted = true
        } else if (event.key === Qt.Key_Tab
                   || event.key === Qt.Key_Backtab) {
            // F3: Tab is trapped as movement while shown; it
            // must never focus controls behind the open menu.
            root._spaceArmed = false
            const dir = (event.key === Qt.Key_Backtab
                || (event.modifiers & Qt.ShiftModifier)) ? -1 : 1
            if (inSub) root.moveSub(dir)
            else { root.move(dir); root.syncSubAfterParentNav() }
            event.accepted = true
        } else if (event.key === Qt.Key_PageDown
                   || event.key === Qt.Key_PageUp) {
            root._spaceArmed = false
            root.page(event.key === Qt.Key_PageDown ? 1 : -1, inSub)
            event.accepted = true
        } else if (event.key === (root._rtl ? Qt.Key_Right
                                            : Qt.Key_Left)) {
            // F7: back-arrow closes the submenu (mirrored in RTL).
            root._spaceArmed = false
            if (root._subParent >= 0) {
                root.closeSubmenu(); event.accepted = true
            }
        } else if (event.key === (root._rtl ? Qt.Key_Left
                                            : Qt.Key_Right)) {
            root._spaceArmed = false
            if (!inSub && root.entryEnabled(root.currentIndex)
                    && root.hasSubmenu(root.currentIndex)) {
                root.openSubmenu(root.currentIndex, true)
                root._inSub = true
                event.accepted = true
            }
        } else if (event.key === Qt.Key_Up) {
            root._spaceArmed = false
            if (inSub) root.moveSub(-1)
            else { root.move(-1); root.syncSubAfterParentNav() }
            event.accepted = true
        } else if (event.key === Qt.Key_Down) {
            root._spaceArmed = false
            if (inSub) root.moveSub(1)
            else { root.move(1); root.syncSubAfterParentNav() }
            event.accepted = true
        } else if (event.key === Qt.Key_Return
                   || event.key === Qt.Key_Enter) {
            root._spaceArmed = false
            if (inSub) root.activateSub(root._subIndex)
            else root.activate(root.currentIndex)
            event.accepted = true
        } else if (event.key === Qt.Key_Space) {
            if (!event.isAutoRepeat && root._shown) {
                root._spaceArmed = true
                root._spaceInSub = inSub
                root._spaceIndex = inSub ? root._subIndex
                                         : root.currentIndex
            }
            event.accepted = true
        } else if (event.key === Qt.Key_Home) {
            root._spaceArmed = false
            if (inSub) { root._subIndex = -1; root.moveSub(1) }
            else {
                root.currentIndex = -1; root.move(1)
                root.syncSubAfterParentNav()
            }
            event.accepted = true
        } else if (event.key === Qt.Key_End) {
            root._spaceArmed = false
            if (inSub) { root._subIndex = 0; root.moveSub(-1) }
            else {
                root.currentIndex = 0; root.move(-1)
                root.syncSubAfterParentNav()
            }
            event.accepted = true
        } else if (event.text.length === 1) { // type-select
            root._spaceArmed = false
            // F10: timed multi-char buffer over normalised
            // labels ("sort" vs "save"); repeating one letter
            // cycles, as before.
            const ch = root._normType(event.text)
            if (ch.length) {
                const now = Date.now()
                root._typeBuffer = (now - root._typeAt > 800)
                    ? ch : root._typeBuffer + ch
                root._typeAt = now
                const buf = root._typeBuffer
                const cycle = buf.length > 1
                    && buf.split("").every(c => c === buf.charAt(0))
                const needle = cycle ? buf.charAt(0) : buf
                const norms = inSub ? root._subMetrics.norms
                                    : root._metrics.norms
                const m = inSub ? root._subModel : root.model
                const len = m.length
                const from = inSub ? root._subIndex
                                   : root.currentIndex
                const start = (buf.length > 1 && !cycle && from >= 0)
                    ? 0 : 1
                for (let n = start; n <= len; ++n) {
                    const i = ((from + n) % len + len) % len
                    const e = m[i]
                    if (e && !e.separator && e.enabled !== false
                            && norms[i]
                            && norms[i].indexOf(needle) === 0) {
                        if (inSub) root._subIndex = i
                        else {
                            root.currentIndex = i
                            root.syncSubAfterParentNav()
                        }
                        break
                    }
                }
            }
            event.accepted = true
        }
    }
    Keys.onReleased: event => {
        if (event.key !== Qt.Key_Space || event.isAutoRepeat) return
        event.accepted = true
        if (!root._spaceArmed) return
        root._spaceArmed = false
        if (!root._shown) return
        if (root._spaceInSub) {
            if (root._subParent >= 0
                    && root._subIndex === root._spaceIndex)
                root.activateSub(root._spaceIndex)
        } else if (root.currentIndex === root._spaceIndex) {
            root.activate(root._spaceIndex)
        }
    }

    // Whole surface (click-away catcher, shadow pair, panel, rows)
    // is Loader-built on first open and destroyed after the exit
    // fade, like GlassDialog: apps declare dozens of menus, and
    // each used to carry its panel + Behaviors + MouseArea from
    // startup for a surface most sessions never open.
    Loader {
        id: menuLoader
        anchors.fill: parent
        active: root._shown || exitHold.running
        sourceComponent: Item {
            id: surface
            // Entrance from a freshly built tree: start hidden, flip
            // _entered next frame so opacity/scale Behaviors run.
            property bool _entered: false
            Component.onCompleted: Qt.callLater(function() {
                surface._entered = true
            })
            // Click-away dismiss (transparent catcher, no dim).
            // Wheel never dismisses (batch377/batch158): a long
            // menu scrolls in its Flickable, elsewhere inert.
            // F9: catcher stays live through the exit fade so
            // the second click of a double-click is swallowed,
            // not delivered to the control behind the panel.
            MouseArea { anchors.fill: parent
                        enabled: root._shown || exitHold.running
                        acceptedButtons: Qt.LeftButton
                            | Qt.RightButton | Qt.MiddleButton
                        onClicked: if (root._shown) root.close() }
            // No menu shadow (Pratik Dec 24): rim/hairline
            // only, mac glass menu sits shadowless.
            GlassPanel {
                id: panel
                x: root._panelX; y: root._panelY
                width: root._panelWidth
                // Long menus scroll inside the window instead of
                // clipping off both ends (20-item menu, small window).
                height: root._panelHeight
                Accessible.role: Accessible.PopupMenu
                enabled: root._shown
                radius: Theme.radiusMenu
                color: root.panelColor
                border.color: Theme.panelHairline; border.width: Theme.hairlineWidth
                opacity: root._shown && surface._entered ? 1 : 0
                scale: (root._shown && surface._entered)
                       || Theme.reduceMotion ? 1 : 0.98
                transformOrigin: root._panelOrigin
                Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs : root._shown ? Theme.menuInMs : Theme.menuOutMs
                                                       easing.type: Easing.OutCubic } }
                Behavior on scale { enabled: !Theme.reduceMotion
                                                     NumberAnimation { duration: root._shown ? Theme.menuInMs : Theme.menuOutMs
                                                     easing.type: Easing.OutCubic } }
                // One hover pill (MenuBar grammar): fades in,
                // snaps row to row -- instant tracking, no
                // glide trail (Pratik Dec 20). Inset 6 from the
                // panel edge, concentric radiusMenuItem.
                Rectangle { id: menuPill; x: 6
                    width: panel.width - 12; height: root.rowHeight
                    radius: Theme.radiusMenuItem
                    color: Theme.appAccent
                    y: 6 + (root.currentIndex >= 0
                            ? root._rowOffset(root.model,
                                              root.currentIndex)
                            : 0) - menuFlick.contentY
                    opacity: root._shown && root.currentIndex >= 0
                             && root.entryEnabled(root.currentIndex)
                             ? 1 : 0
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion
                                  ? Theme.reduceMotionFadeMs : 70
                        easing.type: Easing.OutCubic } } }
                Flickable {
                    id: menuFlick
                    anchors.fill: parent
                    anchors.topMargin: 6; anchors.bottomMargin: 6
                    clip: true
                    contentWidth: width
                    contentHeight: menuCol.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    function ensureVisible(i) {
                        // F2: separators are 9px, rows 28px;
                        // i*rowHeight over-scrolled per separator.
                        const y = root._rowOffset(root.model, i)
                        if (y < menuFlick.contentY)
                            menuFlick.contentY = y
                        else if (y + root.rowHeight
                                 > menuFlick.contentY + menuFlick.height)
                            menuFlick.contentY = y + root.rowHeight
                                                 - menuFlick.height
                    }
                    Connections {
                        target: root
                        function onCurrentIndexChanged() {
                            if (root.currentIndex >= 0)
                                menuFlick.ensureVisible(root.currentIndex)
                        }
                    }
                Column {
                    id: menuCol
                    width: menuFlick.width
            Repeater {
                model: root.model
                delegate: Item {
                    id: row
                    required property var modelData
                    required property int index
                    width: panel.width
                    // Row fields cached once: bindings below used to
                    // re-lookup modelData.separator/.label/.danger
                    // (JS object walks) on every panel resize/hover.
                    readonly property bool _sep: !!row.modelData.separator
                    readonly property string _label:
                        root._metrics.displays
                        && root._metrics.displays[row.index]
                        ? root._metrics.displays[row.index]
                        : (row.modelData.label !== undefined
                           ? String(row.modelData.label) : "")
                    readonly property bool _danger: !!row.modelData.danger
                    readonly property bool _checked: !!row.modelData.checked
                    readonly property bool _hasSub:
                        !!(row.modelData.submenu
                           && row.modelData.submenu.length)
                    readonly property string _glyph:
                        row.modelData.glyph !== undefined
                        ? String(row.modelData.glyph) : ""
                    readonly property string _icon:
                        row.modelData.icon !== undefined
                        ? String(row.modelData.icon) : ""
                    readonly property bool _hasShortcut:
                        row.modelData.shortcut !== undefined
                    readonly property bool _hasWhy:
                        row.modelData.why !== undefined
                    readonly property string _shortcutText: row._hasShortcut
                        ? String(row.modelData.shortcut) : ""
                    readonly property string _whyText: row._hasWhy
                        ? String(row.modelData.why) : ""
                    height: row._sep ? 9 : root.rowHeight
                    // From modelData directly: entryEnabled(index)
                    // re-walked root.model[row.index] per row.
                    readonly property bool enabledRow: !row._sep
                        && row.modelData.enabled !== false
                    readonly property string tail: row.enabledRow
                        ? row._shortcutText : row._whyText
                    readonly property bool hasTail: !row._sep && !row._hasSub
                        && (row.enabledRow ? row._hasShortcut
                                           : row._hasWhy)
                    // One compare per row per hover move: highlight,
                    // check, glyph, label and tail bindings each
                    // re-ran currentIndex === index (5N evaluations
                    // with Theme reads) on every highlight move;
                    // now only the two flipping rows restyle.
                    readonly property bool _current:
                        root.currentIndex === row.index
                    // Row parts direct, visible+content gated: the
                    // menu tree is built on open, so four Loaders
                    // per row were pure open-time allocation; a
                    // hidden part carries no text/icon name.
                    Rectangle { // separator, aligned to the
                        // label column (mac grammar), not ruled
                        // across the glyph gutter
                        visible: row._sep
                        anchors.left: parent.left; anchors.right: parent.right
                        anchors.leftMargin: root._rtl ? 10 : root._labelX
                        anchors.rightMargin: root._rtl ? root._labelX : 10
                        anchors.verticalCenter: parent.verticalCenter
                        height: 1; color: Theme.hairline
                    }
                    // Highlight is the panel's single pill.
                    GlassIcon { // checkmark, drawn never unicode
                        visible: row._checked
                        x: root._rtl ? panel.width - 20 : 6
                        width: 14; height: 14
                        anchors.verticalCenter: parent.verticalCenter
                        name: row._checked ? "check" : ""
                        opacity: row.enabledRow ? 1
                               : Theme.menuDisabledOpacity
                        color: row._current && row.enabledRow
                               ? Theme.appAccentInk : Theme.text
                    }
                    GlassIcon { // leading glyph, drawn (icon entries)
                        visible: !row._sep && row._icon.length > 0
                        x: root._rtl ? panel.width - root._labelX + 9
                                     : root._labelX - 25
                        width: 16; height: 16
                        anchors.verticalCenter: parent.verticalCenter
                        name: row._icon
                        opacity: row._current && row.enabledRow ? 1
                               : row.enabledRow ? 0.72
                               : Theme.menuDisabledOpacity
                        color: row._current && row.enabledRow
                               ? Theme.appAccentInk : Theme.text
                    }
                    Text { // glyph column (text fallback, muted)
                        textFormat: Text.PlainText
                        visible: !row._sep && row._icon.length === 0
                                 && row._glyph.length > 0
                        x: root._rtl ? panel.width - root._labelX + 4
                                     : root._labelX - 28
                        width: 24
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: row._glyph
                        font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        opacity: row._current && row.enabledRow ? 1
                               : row.enabledRow ? 0.72
                               : Theme.menuDisabledOpacity
                        color: row._current && row.enabledRow
                               ? Theme.appAccentInk : Theme.text
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: !row._sep
                        x: root._rtl
                           ? panel.width - root._labelX - width : root._labelX
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(0, panel.width - root._labelX - 12
                               - (row.hasTail
                                  ? tailText.width + 14
                                  : (row._hasSub ? 20 : 0)))
                        elide: Text.ElideRight
                        horizontalAlignment: root._rtl
                            ? Text.AlignRight : Text.AlignLeft
                        text: row._sep ? "" : row._label
                        font.family: Theme.font; font.pixelSize: Theme.fontSize
                        opacity: row.enabledRow ? 1
                               : Theme.menuDisabledOpacity
                        color: row._current && row.enabledRow
                               ? Theme.appAccentInk
                               : (row._danger ? Theme.danger : Theme.text)
                    }
                    Text { id: tailText // shortcut / why-disabled
                        textFormat: Text.PlainText
                        visible: row.hasTail
                        x: root._rtl ? 12
                                     : parent.width - 12 - width
                        width: Math.min(implicitWidth,
                                        panel.width * 0.38)
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: row.hasTail ? row.tail : ""
                        font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        font.letterSpacing: 0.3
                        opacity: row.enabledRow ? 1
                               : Theme.menuDisabledOpacity
                        color: row._current && row.enabledRow
                               ? Theme.appAccentInk
                               : row.enabledRow ? Theme.muted
                               : Theme.text
                    }
                    GlassIcon { // submenu chevron, drawn (chevron-right,
                        // same glyph GlassChevron rotates)
                        visible: row._hasSub
                        x: root._rtl ? 8 : parent.width - 21
                        width: 13; height: 13
                        anchors.verticalCenter: parent.verticalCenter
                        name: row._hasSub
                            ? (root._rtl ? "chevron-left"
                                         : "chevron-right") : ""
                        opacity: row._current && row.enabledRow ? 1
                               : row.enabledRow ? 0.72
                               : Theme.menuDisabledOpacity
                        color: row._current && row.enabledRow
                               ? Theme.appAccentInk : Theme.text
                    }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: row.enabledRow
                        enabled: !row._sep && root._shown
                        acceptedButtons: Qt.LeftButton
                            | Qt.RightButton | Qt.MiddleButton
                        cursorShape: Qt.ArrowCursor
                        // F9 press-drag-release tracking (mac):
                        // press, drag to a row, release selects;
                        // drag-off the panel cancels.
                        property bool _pressing: false
                        onEntered: if (row.enabledRow && !pressed)
                            root.hoverParent(row.index)
                        onPressed: mouse => {
                            if (mouse.button === Qt.LeftButton
                                    && row.enabledRow) {
                                _pressing = true
                                root.hoverParent(row.index)
                            }
                        }
                        onPositionChanged: mouse => {
                            if (!_pressing) return
                            const pt = row.mapToItem(panel,
                                mouse.x, mouse.y)
                            const j = root._rowAt(root.model,
                                pt.y - 6 + menuFlick.contentY)
                            if (j >= 0 && root.entryEnabled(j))
                                root.hoverParent(j)
                        }
                        onReleased: mouse => {
                            if (!_pressing
                                    || mouse.button !== Qt.LeftButton)
                                return
                            _pressing = false
                            const pt = row.mapToItem(panel,
                                mouse.x, mouse.y)
                            if (pt.x < 0 || pt.y < 0
                                    || pt.x > panel.width
                                    || pt.y > panel.height) return
                            if (root.entryEnabled(root.currentIndex))
                                root.clickParent(root.currentIndex)
                        }
                        // Right/middle dismiss on enabled rows,
                        // never invoke; on a disabled row every
                        // button keeps the menu open (uniform).
                        onClicked: mouse => {
                            if (!row.enabledRow) return
                            if (mouse.button !== Qt.LeftButton)
                                root.close()
                        }
                    }
                    Accessible.role: row._sep ? Accessible.Separator
                                              : Accessible.MenuItem
                    Accessible.name: row._sep ? "" : row._label
                    Accessible.description:
                        root._atDescription(row.modelData, row._hasSub)
                    Accessible.checkable:
                        row.modelData.checked !== undefined
                    Accessible.checked: row._checked
                    Accessible.focusable: row.enabledRow
                    Accessible.selected: row._current
                    Accessible.onPressAction:
                        if (row.enabledRow) root.activate(row.index)
                }
            }
                }
                }
            }
            // No submenu shadow (Dec 24, as above).
            // Submenu panel: same delegate logic as the
            // parent panel above (keep row rendering in
            // sync); only entries/metrics/highlight/
            // hover-click targets and _hasSub differ.
            GlassPanel {
                id: subPanel
                x: root._subX; y: root._subY
                width: root._subPanelWidth
                height: root._subPanelHeight
                Accessible.role: Accessible.PopupMenu
                visible: root._subParent >= 0 || opacity > 0.01
                enabled: root._subParent >= 0
                radius: Theme.radiusMenu
                color: root.panelColor
                border.color: Theme.panelHairline; border.width: Theme.hairlineWidth
                opacity: root._shown && surface._entered
                         && root._subParent >= 0 ? 1 : 0
                scale: (root._shown && surface._entered
                        && root._subParent >= 0)
                       || Theme.reduceMotion ? 1 : 0.98
                transformOrigin: root._subOrigin
                Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs : root._subParent >= 0 ? Theme.menuInMs : Theme.menuOutMs
                                                       easing.type: Easing.OutCubic } }
                Behavior on scale { enabled: !Theme.reduceMotion
                                                     NumberAnimation { duration: root._subParent >= 0 ? Theme.menuInMs : Theme.menuOutMs
                                                     easing.type: Easing.OutCubic } }
                Rectangle { id: subPill; x: 6
                    width: subPanel.width - 12
                    height: root.rowHeight
                    radius: Theme.radiusMenuItem
                    color: Theme.appAccent
                    y: 6 + (root._subIndex >= 0
                            ? root._rowOffset(root._subModel,
                                              root._subIndex)
                            : 0) - subFlick.contentY
                    opacity: root._shown && root._subParent >= 0
                             && root._subIndex >= 0
                             && root._subModel[root._subIndex]
                             && !root._subModel[root._subIndex].separator
                             && root._subModel[root._subIndex].enabled
                                !== false ? 1 : 0
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion
                                  ? Theme.reduceMotionFadeMs : 70
                        easing.type: Easing.OutCubic } } }
                Flickable {
                    id: subFlick
                    anchors.fill: parent
                    anchors.topMargin: 6; anchors.bottomMargin: 6
                    clip: true
                    contentWidth: width
                    contentHeight: subCol.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    function ensureVisible(i) {
                        const y = root._rowOffset(root._subModel, i)
                        if (y < subFlick.contentY)
                            subFlick.contentY = y
                        else if (y + root.rowHeight
                                 > subFlick.contentY + subFlick.height)
                            subFlick.contentY = y + root.rowHeight
                                                - subFlick.height
                    }
                    Connections {
                        target: root
                        function on_SubIndexChanged() {
                            if (root._subIndex >= 0)
                                subFlick.ensureVisible(root._subIndex)
                        }
                    }
                Column {
                    id: subCol
                    width: subFlick.width
            Repeater {
                model: root._subModel
                delegate: Item {
                    id: subRow
                    required property var modelData
                    required property int index
                    width: subPanel.width
                    // Row fields cached once: bindings below used to
                    // re-lookup modelData.separator/.label/.danger
                    // (JS object walks) on every panel resize/hover.
                    readonly property bool _sep: !!subRow.modelData.separator
                    readonly property string _label:
                        root._subMetrics.displays
                        && root._subMetrics.displays[subRow.index]
                        ? root._subMetrics.displays[subRow.index]
                        : (subRow.modelData.label !== undefined
                           ? String(subRow.modelData.label) : "")
                    readonly property bool _danger: !!subRow.modelData.danger
                    readonly property bool _checked: !!subRow.modelData.checked
                    readonly property bool _hasSub: false // one level:
                        // a submenu entry's own submenu is not opened
                    // F8: AT still hears a nested submenu exists.
                    readonly property bool _atHasSub:
                        !!(subRow.modelData.submenu
                           && subRow.modelData.submenu.length)
                    readonly property string _glyph:
                        subRow.modelData.glyph !== undefined
                        ? String(subRow.modelData.glyph) : ""
                    readonly property string _icon:
                        subRow.modelData.icon !== undefined
                        ? String(subRow.modelData.icon) : ""
                    readonly property bool _hasShortcut:
                        subRow.modelData.shortcut !== undefined
                    readonly property bool _hasWhy:
                        subRow.modelData.why !== undefined
                    readonly property string _shortcutText: subRow._hasShortcut
                        ? String(subRow.modelData.shortcut) : ""
                    readonly property string _whyText: subRow._hasWhy
                        ? String(subRow.modelData.why) : ""
                    height: subRow._sep ? 9 : root.rowHeight
                    // From modelData directly: entryEnabled(index)
                    // re-walked root.model[subRow.index] per subRow.
                    readonly property bool enabledRow: !subRow._sep
                        && subRow.modelData.enabled !== false
                    readonly property string tail: subRow.enabledRow
                        ? subRow._shortcutText : subRow._whyText
                    readonly property bool hasTail: !subRow._sep && !subRow._hasSub
                        && (subRow.enabledRow ? subRow._hasShortcut
                                           : subRow._hasWhy)
                    // One compare per row per hover move: highlight,
                    // check, glyph, label and tail bindings each
                    // re-ran currentIndex === index (5N evaluations
                    // with Theme reads) on every highlight move;
                    // now only the two flipping rows restyle.
                    readonly property bool _current:
                        root._subIndex === subRow.index
                    // Row parts direct, visible+content gated: the
                    // menu tree is built on open, so four Loaders
                    // per row were pure open-time allocation; a
                    // hidden part carries no text/icon name.
                    Rectangle { // separator, label-aligned
                        visible: subRow._sep
                        anchors.left: parent.left; anchors.right: parent.right
                        anchors.leftMargin: root._rtl ? 10 : root._subLabelX
                        anchors.rightMargin: root._rtl ? root._subLabelX : 10
                        anchors.verticalCenter: parent.verticalCenter
                        height: 1; color: Theme.hairline
                    }
                    // Highlight is the panel's single pill.
                    GlassIcon { // checkmark, drawn never unicode
                        visible: subRow._checked
                        x: root._rtl ? subPanel.width - 20 : 6
                        width: 14; height: 14
                        anchors.verticalCenter: parent.verticalCenter
                        name: subRow._checked ? "check" : ""
                        opacity: subRow.enabledRow ? 1
                               : Theme.menuDisabledOpacity
                        color: subRow._current && subRow.enabledRow
                               ? Theme.appAccentInk : Theme.text
                    }
                    GlassIcon { // leading glyph, drawn (icon entries)
                        visible: !subRow._sep && subRow._icon.length > 0
                        x: root._rtl ? subPanel.width - root._subLabelX + 9
                                     : root._subLabelX - 25
                        width: 16; height: 16
                        anchors.verticalCenter: parent.verticalCenter
                        name: subRow._icon
                        opacity: subRow._current && subRow.enabledRow ? 1
                               : subRow.enabledRow ? 0.72
                               : Theme.menuDisabledOpacity
                        color: subRow._current && subRow.enabledRow
                               ? Theme.appAccentInk : Theme.text
                    }
                    Text { // glyph column (text fallback, muted)
                        textFormat: Text.PlainText
                        visible: !subRow._sep && subRow._icon.length === 0
                                 && subRow._glyph.length > 0
                        x: root._rtl ? subPanel.width - root._subLabelX + 4
                                     : root._subLabelX - 28
                        width: 24
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: subRow._glyph
                        font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        opacity: subRow._current && subRow.enabledRow ? 1
                               : subRow.enabledRow ? 0.72
                               : Theme.menuDisabledOpacity
                        color: subRow._current && subRow.enabledRow
                               ? Theme.appAccentInk : Theme.text
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: !subRow._sep
                        x: root._rtl
                           ? subPanel.width - root._subLabelX - width : root._subLabelX
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(0, subPanel.width - root._subLabelX - 12
                               - (subRow.hasTail
                                  ? subTailText.width + 14
                                  : (subRow._hasSub ? 20 : 0)))
                        elide: Text.ElideRight
                        horizontalAlignment: root._rtl
                            ? Text.AlignRight : Text.AlignLeft
                        text: subRow._sep ? "" : subRow._label
                        font.family: Theme.font; font.pixelSize: Theme.fontSize
                        opacity: subRow.enabledRow ? 1
                               : Theme.menuDisabledOpacity
                        color: subRow._current && subRow.enabledRow
                               ? Theme.appAccentInk
                               : (subRow._danger ? Theme.danger : Theme.text)
                    }
                    Text { id: subTailText // shortcut / why-disabled
                        textFormat: Text.PlainText
                        visible: subRow.hasTail
                        x: root._rtl ? 12
                                     : parent.width - 12 - width
                        width: Math.min(implicitWidth,
                                        subPanel.width * 0.38)
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: subRow.hasTail ? subRow.tail : ""
                        font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        font.letterSpacing: 0.3
                        opacity: subRow.enabledRow ? 1
                               : Theme.menuDisabledOpacity
                        color: subRow._current && subRow.enabledRow
                               ? Theme.appAccentInk
                               : subRow.enabledRow ? Theme.muted
                               : Theme.text
                    }
                    GlassIcon { // submenu chevron, drawn (chevron-right,
                        // same glyph GlassChevron rotates)
                        visible: subRow._hasSub
                        x: root._rtl ? 8 : parent.width - 21
                        width: 13; height: 13
                        anchors.verticalCenter: parent.verticalCenter
                        name: subRow._hasSub
                            ? (root._rtl ? "chevron-left"
                                         : "chevron-right") : ""
                        opacity: subRow._current && subRow.enabledRow ? 1
                               : subRow.enabledRow ? 0.72
                               : Theme.menuDisabledOpacity
                        color: subRow._current && subRow.enabledRow
                               ? Theme.appAccentInk : Theme.text
                    }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: subRow.enabledRow
                        enabled: !subRow._sep && root._subParent >= 0
                        acceptedButtons: Qt.LeftButton
                            | Qt.RightButton | Qt.MiddleButton
                        cursorShape: Qt.ArrowCursor
                        property bool _pressing: false
                        onEntered: if (subRow.enabledRow && !pressed)
                            root.hoverSub(subRow.index)
                        onPressed: mouse => {
                            if (mouse.button === Qt.LeftButton
                                    && subRow.enabledRow) {
                                _pressing = true
                                root.hoverSub(subRow.index)
                            }
                        }
                        onPositionChanged: mouse => {
                            if (!_pressing) return
                            const pt = subRow.mapToItem(subPanel,
                                mouse.x, mouse.y)
                            const j = root._rowAt(root._subModel,
                                pt.y - 6 + subFlick.contentY)
                            const e = root._subModel[j]
                            if (j >= 0 && e && !e.separator
                                    && e.enabled !== false)
                                root.hoverSub(j)
                        }
                        onReleased: mouse => {
                            if (!_pressing
                                    || mouse.button !== Qt.LeftButton)
                                return
                            _pressing = false
                            const pt = subRow.mapToItem(subPanel,
                                mouse.x, mouse.y)
                            if (pt.x < 0 || pt.y < 0
                                    || pt.x > subPanel.width
                                    || pt.y > subPanel.height) return
                            root.activateSub(root._subIndex)
                        }
                        onClicked: mouse => {
                            if (!subRow.enabledRow) return
                            if (mouse.button !== Qt.LeftButton)
                                root.close()
                        }
                    }
                    Accessible.role: subRow._sep
                        ? Accessible.Separator : Accessible.MenuItem
                    Accessible.name: subRow._sep ? "" : subRow._label
                    Accessible.description: root._atDescription(
                        subRow.modelData, subRow._atHasSub)
                    Accessible.checkable:
                        subRow.modelData.checked !== undefined
                    Accessible.checked: subRow._checked
                    Accessible.focusable: subRow.enabledRow
                    Accessible.selected: subRow._current
                    Accessible.onPressAction:
                        if (subRow.enabledRow)
                            root.activateSub(subRow.index)
                }
            }
                }
                }
            }
            readonly property real parentScrollY: menuFlick.contentY
        }
    }
}
