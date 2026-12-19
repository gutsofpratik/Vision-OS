pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
// Glass context / pull-down menu, macOS-first: translucent glass panel,
// hairline, 13px rows, accent hover, danger rows red, checkmarks and
// shortcut hints right-aligned, separators, disabled rows dimmed with
// optional why-disabled tooltip text. Keyboard: Up/Down/Home/End,
// Enter/Space activate, Esc dismisses; type-select jumps by first letter.
// Usage:
//   GlassContextMenu { id: menu; model: [
//       { label: "Open", id: "open", shortcut: "Return" },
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
    // Each entry: { label, id?, glyph?, shortcut?, danger?, enabled?,
    //               checked?, separator?, why? }
    // (glyph = small muted symbol column; why = why-disabled explanation)
    property var model: []
    property int currentIndex: -1
    readonly property color panelColor: Theme.panelColor
    readonly property bool shown: _shown
    property bool _shown: false
    signal triggered(int index, string id)
    signal dismissed()
    // Shared alive gate: visible + Loader active each re-ran the
    // shown/opacity test per fade frame (Dialog/Sheet precedent).
    readonly property bool _alive: root._shown || root._panelOpacity > 0.01
    visible: root._alive
    anchors.fill: parent
    z: 20000

    readonly property int rowHeight: 26
    // Label column x shared by every row (was a hasGlyph ternary
    // re-evaluated in each row's x + width bindings).
    readonly property int _labelX: root.hasGlyph ? 54 : 26
    // Width/height/glyph-column in ONE model walk, cached until the
    // model itself is replaced: three readonly bindings used to
    // re-loop the model independently on every model change.
    property var _metrics: root._computeMetrics()
    onModelChanged: {
        root._metrics = root._computeMetrics()
        // Model replaced under an open menu: a stale index past
        // the new end highlighted nothing and Enter was dead.
        if (root.currentIndex >= (Array.isArray(root.model)
                                  ? root.model.length : 0)
                || root.currentIndex < -1)
            root.currentIndex = -1
    }
    // Model mutated in place (same array reference) never
    // recomputed metrics: width/height/firsts went stale.
    // Callers that mutate instead of replacing call this
    // (GlassWindow.refreshMenus precedent).
    function refresh() { root._metrics = root._computeMetrics() }
    readonly property bool hasGlyph: root._metrics.hasGlyph
    readonly property int menuWidth: root._metrics.width
    readonly property int menuHeight: root._metrics.height
    // Width estimate per code point: flat length*7.2 sized
    // CJK/fullwidth labels at half their real width, so the
    // menu elided them well under the 368 cap. Wide ranges
    // count double; combining marks count zero.
    function _textEst(s, per) {
        let w = 0
        for (let i = 0; i < s.length; ++i) {
            const c = s.charCodeAt(i)
            if (c >= 0x300 && c <= 0x36f) continue // combining
            w += (c >= 0x1100 && (c <= 0x115f || c >= 0x2e80))
                 ? per * 1.85 : per
        }
        return w
    }
    function _computeMetrics() {
        // ONE walk (was two: glyph scan + measure). The glyph
        // column (28) is added once to the widest row at the end --
        // max(need + 28) over rows equals max(need) + 28.
        // Check column (26) + optional glyph column + label +
        // optional shortcut/why column + right padding. The old
        // 190+glyph floor made a 6-item mode menu 218px wide in a
        // 268px Calculator window (reference menu is ~60% of it).
        let glyph = false, labelled = false
        let w = 0, h = 12
        // Array only: a string model has a length too and opened
        // one blank row per character.
        const entries = Array.isArray(root.model) ? root.model : []
        const tops = [] // row y in column space, for tall menus
        // Type-select first letters cached in the same walk: the
        // key handler used to charAt+toLowerCase every label on
        // every keystroke.
        const firsts = []
        for (let i = 0; i < entries.length; ++i) {
            const e = entries[i]
            tops[i] = h - 12
            h += (e && e.separator) ? 9 : rowHeight
            if (!e) continue
            if (e.glyph) glyph = true
            // Label 0/false are real labels; only absent/null/
            // empty skip (they rendered as rows but never
            // counted toward width or type-select).
            if (e.label === undefined || e.label === null
                    || String(e.label).length === 0) continue
            labelled = true
            const labelText = String(e.label)
            // Leading-space labels never type-selected.
            firsts[i] = labelText.trim().charAt(0).toLowerCase()
            let need = 26 + root._textEst(labelText, 7.2) + 16
            const tail = e.shortcut !== undefined ? String(e.shortcut)
                       : (e.enabled === false && e.why !== undefined
                          ? String(e.why) : "")
            if (tail.length) need += root._textEst(tail, 6.8) + 20
            if (need > w) w = need
        }
        if (glyph && labelled) w += 28
        // 150 floor applies AFTER the glyph column (as before):
        // adding 28 to the floored width widened short menus.
        w = Math.max(150, w)
        return { hasGlyph: glyph, width: Math.min(Math.ceil(w), 368),
                 height: h, firsts: firsts, tops: tops }
    }
    // Panel geometry lives on root so the panel tree itself can be
    // Loader-built on first open (below) and destroyed after exit.
    property real _panelX: 0
    property real _panelY: 0
    property int _panelOrigin: Item.TopLeft
    readonly property real _panelOpacity:
        menuLoader.item ? menuLoader.item.panelOpacity : 0
    // Effective window size (root may be unlaid-out at open) and
    // panel size clamped to it: a 368px menu in a 320px window
    // used to draw past the right edge, and a taller-than-window
    // menu clipped rows the keyboard could still select blind.
    readonly property real _effW: root.width > 0 ? root.width
        : (Window.window ? Window.window.width : root.menuWidth)
    readonly property real _effH: root.height > 0 ? root.height
        : (Window.window ? Window.window.height : root.menuHeight)
    readonly property real _panelW: Math.max(0,
        Math.min(root.menuWidth, root._effW - 8))
    readonly property real _panelH: Math.max(0,
        Math.min(root.menuHeight, root._effH - 8))
    // Column offset keeping the keyboard-current row on screen
    // in a tall menu (centred where possible, clamped at ends).
    readonly property real _colY: {
        if (root.currentIndex < 0
                || root.menuHeight <= root._panelH)
            return 6
        const top = root._metrics.tops[root.currentIndex] || 0
        const off = Math.max(0, Math.min(
            top - (root._panelH - 12 - root.rowHeight) / 2,
            root.menuHeight - root._panelH))
        return 6 - off
    }

    function openAt(x, y) {
        if (!isFinite(x) || !isFinite(y)
                || !Array.isArray(root.model)
                || root.model.length === 0)
            return // empty menu used to open a blank panel + steal focus
        // root may not be laid out yet when opened from
        // Component.onCompleted (width 0 clamps every menu to x=4);
        // fall back to the window size, which is already known.
        const rw = root.width > 0 ? root.width
                 : (Window.window ? Window.window.width : 0)
        const rh = root.height > 0 ? root.height
                 : (Window.window ? Window.window.height : 0)
        const mw = root._panelW, mh = root._panelH
        root._panelX = Math.max(4, Math.min(x, rw - mw - 4))
        root._panelY = Math.max(4, Math.min(y, rh - mh - 4))
        // Scale out of the corner nearest the requested anchor point.
        const right = x > root._panelX + mw / 2
        const bottom = y > root._panelY + mh / 2
        root._panelOrigin = bottom
            ? (right ? Item.BottomRight : Item.BottomLeft)
            : (right ? Item.TopRight : Item.TopLeft)
        root.currentIndex = -1
        root._shown = true
        root.forceActiveFocus()
    }
    function close() {
        if (root._shown) { root._shown = false; root.dismissed() }
    }
    function entryEnabled(i) {
        if (!Array.isArray(root.model)) return false
        const e = root.model[i]
        return !!e && !e.separator && e.enabled !== false
    }
    function move(dir) {
        if (!Array.isArray(root.model) || root.model.length === 0)
            return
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
        // AT press on a closed menu's rows triggered actions
        // for a surface that was not up (Dialog precedent).
        if (!root._shown || !root.entryEnabled(i)) return
        const e = root.model[i]
        root._shown = false
        root.triggered(i, e.id !== undefined ? String(e.id) : String(e.label))
    }

    focus: root._shown
    // One key handler (was six): Space must be claimed here before
    // the type-select branch below sees its " " text.
    Keys.onPressed: event => {
        Theme.keyboardFocus = true
        if (!root._shown) return // focus can outlive the menu
        if (event.key === Qt.Key_Escape) {
            root.close(); event.accepted = true
        } else if (event.key === Qt.Key_Up) {
            root.move(-1); event.accepted = true
        } else if (event.key === Qt.Key_Down) {
            root.move(1); event.accepted = true
        } else if (event.key === Qt.Key_Return
                   || event.key === Qt.Key_Enter
                   || event.key === Qt.Key_Space) {
            // Held Enter auto-repeats: activate once per press.
            if (!event.isAutoRepeat)
                root.activate(root.currentIndex)
            event.accepted = true
        } else if (event.key === Qt.Key_Home) {
            root.currentIndex = -1; root.move(1); event.accepted = true
        } else if (event.key === Qt.Key_End) {
            root.currentIndex = 0; root.move(-1); event.accepted = true
        } else if (event.text.length === 1
                   && (event.modifiers === Qt.NoModifier
                       || event.modifiers === Qt.ShiftModifier)) {
            // type-select (Ctrl/Cmd+letter is a shortcut, not a
            // jump: it used to move the highlight too)
            const ch = event.text.toLowerCase()
            const firsts = root._metrics.firsts
            const m = Array.isArray(root.model) ? root.model : []
            const len = m.length
            for (let n = 1; n <= len; ++n) {
                const i = (root.currentIndex + n) % len
                const e = m[i]
                if (e && !e.separator && e.enabled !== false
                        && firsts[i] === ch) {
                    root.currentIndex = i; break
                }
            }
            event.accepted = true
        }
    }

    // Whole surface (click-away catcher, shadow pair, panel, rows)
    // is Loader-built on first open and destroyed after the exit
    // fade, like GlassDialog: apps declare dozens of menus, and
    // each used to carry its panel + Behaviors + MouseArea from
    // startup for a surface most sessions never open.
    Loader {
        id: menuLoader
        width: parent.width; height: parent.height
        active: root._alive
        sourceComponent: Item {
            id: surface
            readonly property real panelOpacity: panel.opacity
            // Entrance from a freshly built tree: start hidden, flip
            // _entered next frame so opacity/scale Behaviors run.
            property bool _entered: false
            // Shared in gate for panel opacity + scale.
            readonly property bool _in: root._shown && surface._entered
            function _enter() { surface._entered = true }
            Component.onCompleted: Qt.callLater(surface._enter)
            // Click-away dismiss (transparent catcher, no dim).
            MouseArea { width: parent.width; height: parent.height
                        enabled: root._shown
                        onClicked: root.close()
                        onWheel: root.close() }
            // Soft shadow: two offset translucent rounded rects
            // under the panel (compositor shadow is KWin's job
            // for windows; menus draw their own).
            Rectangle { x: panel.x; y: panel.y + Theme.shadowAnchoredY
                        width: panel.width
                        height: panel.height; radius: Theme.radiusMenu
                        color: Theme.shadowSoft; opacity: panel.opacity }
            Rectangle { x: panel.x; y: panel.y + Theme.shadowContactY
                        width: panel.width
                        height: panel.height; radius: Theme.radiusMenu
                        color: Theme.shadowSoft
                        opacity: panel.opacity * Theme.shadowContactOpacity }
            Rectangle {
                id: panel
                x: root._panelX; y: root._panelY
                width: root._panelW
                // Taller/wider than the window: clamp + clip
                // instead of drawing past the window edge; the
                // column follows the keyboard-current row.
                height: root._panelH
                clip: true
                radius: Theme.radiusMenu
                color: root.panelColor
                border.color: Theme.hairline; border.width: 1
                opacity: surface._in ? 1 : 0
                scale: surface._in
                       || Theme.reduceMotion ? 1 : 0.97
                transformOrigin: root._panelOrigin
                Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs : root._shown ? Theme.menuInMs : Theme.menuOutMs
                                                       easing.type: Easing.OutCubic } }
                Behavior on scale { enabled: !Theme.reduceMotion
                                                     NumberAnimation { duration: root._shown ? Theme.menuInMs : Theme.menuOutMs
                                                     easing.type: Easing.OutCubic } }
                Column {
            x: 0; y: root._colY; width: parent.width
            height: root.menuHeight - 12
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
                    // Null entry in the model crashed every row
                    // binding below; metrics already skip nulls.
                    readonly property var _md: row.modelData || ({})
                    readonly property bool _sep: !!row._md.separator
                    readonly property string _label:
                        row._md.label !== undefined
                        ? String(row._md.label) : ""
                    readonly property bool _danger: !!row._md.danger
                    readonly property bool _checked: !!row._md.checked
                    // Unchecked-but-checkable rows reported
                    // checkable:false to AT (only checked
                    // rows did), so the toggle state was
                    // invisible until it was on.
                    readonly property bool _checkable:
                        row._md.checked !== undefined
                    readonly property string _glyph:
                        row._md.glyph !== undefined
                        ? String(row._md.glyph) : ""
                    readonly property bool _hasShortcut:
                        row._md.shortcut !== undefined
                    readonly property bool _hasWhy:
                        row._md.why !== undefined
                    readonly property string _shortcutText: row._hasShortcut
                        ? String(row._md.shortcut) : ""
                    readonly property string _whyText: row._hasWhy
                        ? String(row._md.why) : ""
                    height: row._sep ? 9 : root.rowHeight
                    // From modelData directly: entryEnabled(index)
                    // re-walked root.model[row.index] per row.
                    readonly property bool enabledRow: !row._sep
                        && row._md.enabled !== false
                    readonly property string tail: row.enabledRow
                        ? row._shortcutText : row._whyText
                    readonly property bool hasTail: !row._sep
                        && (row._hasShortcut
                            || (!row.enabledRow && row._hasWhy))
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
                    Rectangle { // separator
                        visible: row._sep
                        x: 12; y: (parent.height - 1) / 2
                        width: parent.width - 24
                        height: 1; color: Theme.hairline
                    }
                    Rectangle { // hover / keyboard highlight: only the
                        // current row's rect is visible at all (every
                        // row used to render a transparent rect).
                        visible: row.enabledRow && row._current
                        x: 5; width: parent.width - 10
                        height: parent.height
                        radius: 6
                        color: Theme.accentFill
                    }
                    GlassIcon { // checkmark, drawn never unicode
                        visible: row._checked
                        x: 6; width: 14; height: 14
                        y: (parent.height - 14) / 2
                        name: row._checked ? "check" : ""
                        color: row._current ? Theme.accentInk : Theme.text
                    }
                    Text { // glyph column (optional, muted, fixed width)
                        visible: !row._sep && root.hasGlyph
                        x: 26; width: 24
                        y: (parent.height - height) / 2
                        text: !row._sep && root.hasGlyph ? row._glyph : ""
                        font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        opacity: row.enabledRow ? 1 : 0.6
                        color: row._current && row.enabledRow
                               ? Theme.accentInk : Theme.muted
                    }
                    Text {
                        visible: !row._sep
                        x: root._labelX
                        y: (parent.height - height) / 2
                        width: Math.max(0, panel.width - root._labelX
                               - 12 - (row.hasTail
                                  ? tailText.implicitWidth + 14 : 0))
                        elide: Text.ElideRight
                        text: row._sep ? "" : row._label
                        font.family: Theme.font; font.pixelSize: Theme.fontSize
                        opacity: row.enabledRow ? 1 : 0.6
                        color: row._current && row.enabledRow
                               ? Theme.accentInk
                               : (row._danger ? Theme.dangerText
                                              : Theme.text)
                    }
                    Text { id: tailText // shortcut / why-disabled
                        visible: row.hasTail
                        x: parent.width - width - 12
                        y: (parent.height - height) / 2
                        text: row.hasTail ? row.tail : ""
                        font.family: Theme.font
                        font.pixelSize: Theme.callout
                        opacity: row.enabledRow ? 1 : 0.85
                        color: row._current && row.enabledRow
                               ? Theme.accentInk : Theme.muted
                    }
                    MouseArea {
                        width: parent.width; height: parent.height
                        // No hover delivery on separator/disabled rows:
                        // onEntered only ever selects enabled rows.
                        hoverEnabled: row.enabledRow
                        enabled: !row._sep
                        onEntered: if (row.enabledRow) root.currentIndex = row.index
                        onClicked: root.activate(row.index)
                        // Wheel over the panel moves the highlight
                        // (the click-away catcher only sees wheel
                        // outside the panel; tall menus need this).
                        onWheel: wheel => {
                            // Trackpads report pixelDelta with
                            // angleDelta 0: that read as "down"
                            // on every jitter event.
                            var d = wheel.angleDelta.y !== 0
                                  ? wheel.angleDelta.y
                                  : wheel.pixelDelta.y
                            if (d !== 0)
                                root.move(d > 0 ? -1 : 1)
                            wheel.accepted = true
                        }
                    }
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: row._label
                    Accessible.ignored: row._sep
                    Accessible.checkable: row._checkable
                    Accessible.checked: row._checked
                    Accessible.onPressAction: root.activate(row.index)
                }
            }
                }
            }
        }
    }
}
