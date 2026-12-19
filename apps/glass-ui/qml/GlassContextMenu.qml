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
    // Each entry: { label, id?, icon?, glyph?, shortcut?, danger?, enabled?,
    //               checked?, separator?, why? }
    // (icon = GlassIcon name, drawn leading glyph on EVERY row --
    // round2 2:22/round1 7:52; glyph = text fallback; rows with
    // neither get a muted dot, never a blank column. why =
    // why-disabled explanation)
    property var model: []
    property int currentIndex: -1
    readonly property color panelColor: Theme.menuGlass
    property int minWidth: 0 // popup buttons: menu at least field-wide
    readonly property bool shown: _shown
    property bool _shown: false
    signal triggered(int index, string id)
    signal dismissed()
    visible: root._shown || root._panelOpacity > 0.01
    anchors.fill: parent
    z: 20000

    readonly property int rowHeight: Theme.menuRow
    // Label column x shared by every row (was a hasGlyph ternary
    // re-evaluated in each row's x + width bindings).
    // Check column collapses when nothing is checked (no dead
    // gutter); glyph column adds its 28 when present.
    // Glyph column is ALWAYS reserved for labelled menus (frames
    // show a leading glyph on every row, not only glyph menus).
    readonly property int _labelX: (root._metrics.hasChecked ? 26 : 12) + 28
    // Width/height/glyph-column in ONE model walk, cached until the
    // model itself is replaced: three readonly bindings used to
    // re-loop the model independently on every model change.
    property var _metrics: root._computeMetrics()
    onModelChanged: root._metrics = root._computeMetrics()
    readonly property bool hasGlyph: root._metrics.hasGlyph
    readonly property int menuWidth: root._metrics.width
    readonly property int menuHeight: root._metrics.height
    function _computeMetrics() {
        // ONE walk (was two: glyph scan + measure). The glyph
        // column (28) is added once to the widest row at the end --
        // max(need + 28) over rows equals max(need) + 28.
        // Check column (26) + optional glyph column + label +
        // optional shortcut/why column + right padding. The old
        // 190+glyph floor made a 6-item mode menu 218px wide in a
        // 268px Calculator window (reference menu is ~60% of it).
        let glyph = false, labelled = false, checked = false
        let w = 0, h = 12
        // Type-select first letters cached in the same walk: the
        // key handler used to charAt+toLowerCase every label on
        // every keystroke.
        const firsts = []
        for (let i = 0; i < model.length; ++i) {
            const e = model[i]
            h += (e && e.separator) ? 9 : rowHeight
            if (!e) continue
            if (e.glyph || e.icon) glyph = true
            if (e.checked) checked = true
            if (!e.label) continue
            labelled = true
            firsts[i] = e.label.charAt(0).toLowerCase()
            let need = (checked ? 26 : 12) + e.label.length * 7.2 + 16
            const tail = e.shortcut !== undefined ? String(e.shortcut)
                       : (e.enabled === false && e.why !== undefined
                          ? String(e.why) : "")
            if (tail.length) need += tail.length * 6.8 + 20
            if (need > w) w = need
        }
        if (labelled) w += 28 // leading-glyph column, always
        // 150 floor applies AFTER the glyph column (as before):
        // adding 28 to the floored width widened short menus.
        w = Math.max(150, root.minWidth, w)
        return { hasGlyph: glyph, hasChecked: checked,
                 width: Math.min(Math.ceil(w), Math.max(368, root.minWidth)),
                 height: h, firsts: firsts }
    }
    // Panel geometry lives on root so the panel tree itself can be
    // Loader-built on first open (below) and destroyed after exit.
    property real _panelX: 0
    property real _panelY: 0
    property int _panelOrigin: Item.TopLeft
    readonly property real _panelOpacity:
        menuLoader.item ? menuLoader.item.panelOpacity : 0

    function openAt(x, y) {
        // root may not be laid out yet when opened from
        // Component.onCompleted (width 0 clamps every menu to x=4);
        // fall back to the window size, which is already known.
        const rw = root.width > 0 ? root.width
                 : (Window.window ? Window.window.width : 0)
        const rh = root.height > 0 ? root.height
                 : (Window.window ? Window.window.height : 0)
        const mw = root.menuWidth, mh = root.menuHeight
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
        if (!root.entryEnabled(i)) return
        const e = root.model[i]
        root._shown = false
        root.triggered(i, e.id !== undefined ? String(e.id) : String(e.label))
    }

    focus: root._shown
    // One key handler (was six): Space must be claimed here before
    // the type-select branch below sees its " " text.
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape) {
            root.close(); event.accepted = true
        } else if (event.key === Qt.Key_Up) {
            root.move(-1); event.accepted = true
        } else if (event.key === Qt.Key_Down) {
            root.move(1); event.accepted = true
        } else if (event.key === Qt.Key_Return
                   || event.key === Qt.Key_Enter
                   || event.key === Qt.Key_Space) {
            root.activate(root.currentIndex); event.accepted = true
        } else if (event.key === Qt.Key_Home) {
            root.currentIndex = -1; root.move(1); event.accepted = true
        } else if (event.key === Qt.Key_End) {
            root.currentIndex = 0; root.move(-1); event.accepted = true
        } else if (event.text.length === 1) { // type-select
            const ch = event.text.toLowerCase()
            const firsts = root._metrics.firsts
            const m = root.model, len = m.length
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
        anchors.fill: parent
        active: root._shown || root._panelOpacity > 0.01
        sourceComponent: Item {
            id: surface
            readonly property real panelOpacity: panel.opacity
            // Entrance from a freshly built tree: start hidden, flip
            // _entered next frame so opacity/scale Behaviors run.
            property bool _entered: false
            Component.onCompleted: Qt.callLater(function() {
                surface._entered = true
            })
            // Click-away dismiss (transparent catcher, no dim).
            MouseArea { anchors.fill: parent; enabled: root._shown
                        onClicked: root.close()
                        onWheel: root.close() }
            // Soft shadow: two offset translucent rounded rects
            // under the panel (compositor shadow is KWin's job
            // for windows; menus draw their own).
            Rectangle { x: panel.x; y: panel.y + 5; width: panel.width
                        height: panel.height; radius: Theme.radiusMenu
                        color: Theme.shadowSoft; opacity: panel.opacity }
            Rectangle { x: panel.x; y: panel.y + 2; width: panel.width
                        height: panel.height; radius: Theme.radiusMenu
                        color: Theme.shadowSoft; opacity: panel.opacity * 0.7 }
            Rectangle {
                id: panel
                x: root._panelX; y: root._panelY
                width: root.menuWidth
                // Long menus scroll inside the window instead of
                // clipping off both ends (20-item menu, small window).
                height: Math.min(root.menuHeight,
                                 Math.max(120, root.height - 8))
                radius: Theme.radiusMenu
                color: root.panelColor
                border.color: Theme.hairline; border.width: 1
                opacity: root._shown && surface._entered ? 1 : 0
                scale: (root._shown && surface._entered)
                       || Theme.reduceMotion ? 1 : 0.97
                transformOrigin: root._panelOrigin
                Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs : root._shown ? Theme.menuInMs : Theme.menuOutMs
                                                       easing.type: Easing.OutCubic } }
                Behavior on scale { enabled: !Theme.reduceMotion
                                                     NumberAnimation { duration: root._shown ? Theme.menuInMs : Theme.menuOutMs
                                                     easing.type: Easing.OutCubic } }
                Flickable {
                    id: menuFlick
                    anchors.fill: parent
                    anchors.topMargin: 6; anchors.bottomMargin: 6
                    clip: true
                    contentWidth: width
                    contentHeight: menuCol.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    function ensureVisible(i) {
                        const y = i * root.rowHeight
                        if (y < contentY)
                            contentY = y
                        else if (y + root.rowHeight > contentY + height)
                            contentY = y + root.rowHeight - height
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
                        row.modelData.label !== undefined
                        ? String(row.modelData.label) : ""
                    readonly property bool _danger: !!row.modelData.danger
                    readonly property bool _checked: !!row.modelData.checked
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
                        anchors.left: parent.left; anchors.right: parent.right
                        anchors.leftMargin: 10; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        height: 1; color: Theme.hairline
                    }
                    Rectangle { // hover / keyboard highlight: only the
                        // current row's rect is visible at all (every
                        // row used to render a transparent rect).
                        visible: row.enabledRow && row._current
                        anchors.fill: parent
                        anchors.leftMargin: 5; anchors.rightMargin: 5
                        radius: 6
                        color: Theme.appAccent
                    }
                    GlassIcon { // checkmark, drawn never unicode
                        visible: row._checked
                        x: 6; width: 14; height: 14
                        anchors.verticalCenter: parent.verticalCenter
                        name: row._checked ? "check" : ""
                        color: row._current ? Theme.appAccentInk : Theme.text
                    }
                    GlassIcon { // leading glyph, drawn (icon entries)
                        visible: !row._sep && row._icon.length > 0
                        x: root._labelX - 26; width: 16; height: 16
                        anchors.verticalCenter: parent.verticalCenter
                        name: row._icon
                        opacity: row.enabledRow ? 1 : 0.6
                        color: row._current && row.enabledRow
                               ? Theme.appAccentInk : Theme.muted
                    }
                    Rectangle { // dot fallback: glyph column never blank
                        visible: !row._sep && row._icon.length === 0
                                 && row._glyph.length === 0
                        x: root._labelX - 20; width: 5; height: 5; radius: 2.5
                        anchors.verticalCenter: parent.verticalCenter
                        opacity: row.enabledRow ? 0.55 : 0.35
                        color: row._current && row.enabledRow
                               ? Theme.appAccentInk : Theme.muted
                    }
                    Text { // glyph column (text fallback, muted)
                        visible: !row._sep && row._icon.length === 0
                                 && row._glyph.length > 0
                        x: root._labelX - 28; width: 24
                        anchors.verticalCenter: parent.verticalCenter
                        text: row._glyph
                        font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        opacity: row.enabledRow ? 1 : 0.6
                        color: row._current && row.enabledRow
                               ? Theme.appAccentInk : Theme.muted
                    }
                    Text {
                        visible: !row._sep
                        x: root._labelX
                        anchors.verticalCenter: parent.verticalCenter
                        width: panel.width - root._labelX - 12
                               - (row.hasTail
                                  ? tailText.implicitWidth + 14 : 0)
                        elide: Text.ElideRight
                        text: row._sep ? "" : row._label
                        font.family: Theme.font; font.pixelSize: Theme.fontSize
                        opacity: row.enabledRow ? 1 : 0.6
                        color: row._current && row.enabledRow
                               ? Theme.appAccentInk
                               : (row._danger ? Theme.danger : Theme.text)
                    }
                    Text { id: tailText // shortcut / why-disabled
                        visible: row.hasTail
                        anchors.right: parent.right; anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.hasTail ? row.tail : ""
                        font.family: Theme.font
                        font.pixelSize: Theme.callout
                        opacity: row.enabledRow ? 1 : 0.85
                        color: row._current && row.enabledRow
                               ? Theme.appAccentInk : Theme.muted
                    }
                    MouseArea {
                        anchors.fill: parent
                        // No hover delivery on separator/disabled rows:
                        // onEntered only ever selects enabled rows.
                        hoverEnabled: row.enabledRow
                        enabled: !row._sep
                        cursorShape: Qt.ArrowCursor
                        onEntered: if (row.enabledRow) root.currentIndex = row.index
                        onClicked: root.activate(row.index)
                    }
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: row._label
                    Accessible.onPressAction: root.activate(row.index)
                }
            }
                }
                }
            }
        }
    }
}
