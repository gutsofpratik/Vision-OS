import QtQuick
// Share popover, round1 7:48 Notes grammar: arrow nub pointing at
// the toolbar share glyph, header (app icon + title + subtitle),
// hairline, destination rows with a leading glyph each, hairline,
// utility rows (Copy / Edit Extensions...). Row hover is GREY
// (Theme.popoverRowHover), never the accent -- accent hover is
// menu grammar (round2 2:22), Share rows stay quiet.
// Usage:
//   GlassSharePopover { id: share; title: "bcn"; subtitle: "Notes"
//       icon: "note"; model: [
//           { label: "Mail", id: "mail", icon: "mail" },
//           { separator: true },
//           { label: "Copy", id: "copy", icon: "copy" } ]
//       onTriggered: (index, id) => ... }
// Adaptive rows (Dec 23): a row may carry iconUrl (the installed
// app's real artwork from ShareTargets) + detail ("Message",
// "Mail", ...); app rows are taller, utility rows stay 32. An
// { empty: true } row is the honest no-targets state -- text
// only, never a faded fake app.
//   share.openAt(shareButton)
// Security batch811 + Batch1062 (Testing1059 F1-F10): every Text is PlainText (file
// names / URLs / .desktop Names are untrusted markup), full
// keyboard grammar like GlassContextMenu (arrows/Home/End/
// type-select/Return/Space, Tab trapped, Esc dismisses), rows
// scroll inside a capped panel with the wheel contained, no
// dead header space, pressed state, rows inert while closing,
// detail capped/elided, duplicates disambiguated, complete AT,
// RTL mirroring, icon-error fallback, firmer Clear/Tinted-aware
// material. Original component, MacTahoe symbolic glyphs only.
GlassPopover {
    id: root
    property string title: ""
    property string subtitle: ""
    property string icon: "" // GlassIcon name, header, plain (no disc)
    property var model: []
    property int currentIndex: -1
    signal triggered(int index, string id)
    showArrow: true
    panelWidth: 292
    // Never open an empty arrow panel (F4); callers with no
    // targets pass the honest { empty: true } row instead.
    canOpen: root.model && root.model.length > 0
    readonly property bool _hasHeader: root.title.length > 0
        || root.subtitle.length > 0 || root.icon.length > 0
    readonly property int _headerH: root._hasHeader ? 57 : 0
    readonly property int _maxRowsH: 420
    // Header (only when present) + capped rows + padding. The
    // Flickable below is bound to the panel's real height, so a
    // short window scrolls instead of spilling (F3/F4).
    panelHeight: root._headerH
        + Math.min(root._rowsH, root._maxRowsH) + 16
    readonly property int _rowsH: {
        let h = 0
        for (let i = 0; i < root.model.length; ++i)
            h += root._rowHeight(root.model[i])
        return h
    }
    function _rowHeight(r) {
        return !r ? 0 : r.separator ? 9 : r.empty ? 52
             : (r.iconUrl || r.detail) ? 38 : 32
    }
    function _rowOffset(i) {
        let y = 0
        for (let n = 0; n < i && n < root.model.length; ++n)
            y += root._rowHeight(root.model[n])
        return y
    }
    function _enabledAt(i) {
        const r = root.model[i]
        return !!r && !r.separator && !r.empty
            && r.enabled !== false
    }
    function move(dir) {
        const len = root.model.length
        let i = root.currentIndex
        for (let n = 0; n < len; ++n) {
            i = (i + dir + len) % len
            if (root._enabledAt(i)) {
                root.currentIndex = i
                return
            }
        }
    }
    function activate(i) {
        if (!root.shown || !root._enabledAt(i)) return
        const r = root.model[i]
        root.close()
        root.triggered(i, r.id !== undefined ? String(r.id)
            : root._displayLabel(i))
    }
    // Duplicate label+detail rows get a (2)/(3) suffix so rows
    // (and id-less triggered ids) stay distinguishable (F6).
    function _displayLabel(i) {
        const r = root.model[i]
        if (!r) return ""
        const label = r.label !== undefined ? String(r.label) : ""
        const detail = r.detail !== undefined ? String(r.detail) : ""
        let seen = 0
        for (let n = 0; n <= i && n < root.model.length; ++n) {
            const o = root.model[n]
            if (o && !o.separator && !o.empty
                    && String(o.label !== undefined ? o.label : "")
                        === label
                    && String(o.detail !== undefined ? o.detail : "")
                        === detail)
                seen++
        }
        return seen > 1 ? label + " (" + seen + ")" : label
    }
    onShownChanged: {
        root.currentIndex = -1
        root._spaceArmed = false
        if (root.shown) rowsFlick.contentY = 0
    }
    onModelChanged: if (root.shown) root.currentIndex = -1
    onCurrentIndexChanged: {
        if (root.currentIndex < 0) return
        const y = root._rowOffset(root.currentIndex)
        const h = root._rowHeight(root.model[root.currentIndex])
        if (y < rowsFlick.contentY)
            rowsFlick.contentY = y
        else if (y + h > rowsFlick.contentY + rowsFlick.height)
            rowsFlick.contentY = y + h - rowsFlick.height
    }
    Accessible.role: Accessible.Grouping
    Accessible.name: root.title.length > 0 ? root.title
                                            : qsTr("Share")
    // Keyboard grammar mirrors GlassContextMenu (F2): Tab is
    // trapped as row movement so focus can never strand behind
    // the popover with Esc dead; Space arms on press, fires on
    // release; Ctrl/Alt/Meta chords are inert.
    property bool _spaceArmed: false
    Keys.onPressed: event => {
        const modified = (event.modifiers
            & (Qt.ControlModifier | Qt.AltModifier
               | Qt.MetaModifier)) !== 0
        if (event.key === Qt.Key_Escape) {
            if (root._spaceArmed) root._spaceArmed = false
            else root.close()
        } else if (modified) {
            // inert, but claimed so chords don't leak behind
        } else if (event.key === Qt.Key_Down
                   || event.key === Qt.Key_Tab) {
            root._spaceArmed = false; root.move(1)
        } else if (event.key === Qt.Key_Up
                   || event.key === Qt.Key_Backtab) {
            root._spaceArmed = false; root.move(-1)
        } else if (event.key === Qt.Key_Home) {
            root._spaceArmed = false
            root.currentIndex = -1; root.move(1)
        } else if (event.key === Qt.Key_End) {
            root._spaceArmed = false
            root.currentIndex = 0; root.move(-1)
        } else if (event.key === Qt.Key_Return
                   || event.key === Qt.Key_Enter) {
            root._spaceArmed = false
            root.activate(root.currentIndex)
        } else if (event.key === Qt.Key_Space) {
            if (!event.isAutoRepeat && root.shown
                    && root._enabledAt(root.currentIndex))
                root._spaceArmed = true
        } else if (event.text.length === 1) { // type-select
            root._spaceArmed = false
            const ch = event.text.toLowerCase()
            const len = root.model.length
            for (let n = 1; n <= len; ++n) {
                const i = (root.currentIndex + n) % len
                const r = root.model[i]
                if (root._enabledAt(i) && r.label !== undefined
                        && String(r.label).charAt(0).toLowerCase()
                            === ch) {
                    root.currentIndex = i
                    break
                }
            }
        }
        event.accepted = true
    }
    Keys.onReleased: event => {
        if (event.key !== Qt.Key_Space || event.isAutoRepeat) return
        event.accepted = true
        if (!root._spaceArmed) return
        root._spaceArmed = false
        if (root.shown) root.activate(root.currentIndex)
    }

    // Firmer material (F10): no in-window backdrop blur exists,
    // so the Share panel carries a Clear/Tinted-aware fill over
    // menuGlass -- Clear stays the clearer of the two, Tinted
    // dark is charcoal (never white), text never ghosts over
    // busy wallpaper. Inset -14 covers the panel exactly.
    Rectangle {
        anchors.fill: parent
        anchors.margins: -14
        radius: Theme.radiusPopover
        color: Theme.solidGlass
            ? (Theme.dark ? "#232323" : "#f2f2f5")
            : Theme.dark
              ? Qt.rgba(0.13, 0.13, 0.14,
                        0.90 + Theme.glassAlpha * 0.10)
              : Qt.rgba(0.98, 0.98, 0.99,
                        0.92 + Theme.glassAlpha * 0.08)
        border.color: Theme.hairline; border.width: 1
    }
    Item {
        anchors.fill: parent
        anchors.margins: -6 // popover content margin is 14; rows inset 8
        LayoutMirroring.enabled:
            Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        Item { // header: icon left, title over subtitle
            id: header
            visible: root._hasHeader
            width: parent.width; height: 56
            Accessible.role: Accessible.StaticText
            Accessible.name: [root.title, root.subtitle]
                .filter(s => s.length > 0).join(", ")
            Accessible.ignored: !root._hasHeader
            GlassIcon {
                visible: root.icon.length > 0
                x: 8; anchors.verticalCenter: parent.verticalCenter
                width: 36; height: 36
                name: root.icon.length > 0 ? root.icon : ""
                color: Theme.appAccentText
            }
            Column {
                x: root.icon.length > 0 ? 56 : 8
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, parent.width - x - 8)
                spacing: 1
                Text { width: parent.width; elide: Text.ElideRight
                       textFormat: Text.PlainText
                       text: root.title; color: Theme.text
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize
                       font.weight: Font.DemiBold }
                Text { visible: root.subtitle.length > 0
                       width: parent.width; elide: Text.ElideRight
                       textFormat: Text.PlainText
                       text: root.subtitle; color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead }
            }
        }
        Rectangle { // hairline under header
            visible: root._hasHeader
            y: 56
            width: parent.width; height: 1; color: Theme.hairline
        }
        Flickable {
            id: rowsFlick
            y: root._headerH
            width: parent.width
            // Bound to the real (window-clamped) panel height:
            // rows scroll, never paint past the panel (F3).
            height: Math.max(0, parent.height - root._headerH)
            clip: true
            contentWidth: width
            contentHeight: rowsCol.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            // Always interactive: wheel is contained on the
            // panel even when rows fit, never scrolls behind.
            interactive: true
            Column {
                id: rowsCol
                width: rowsFlick.width
                spacing: 0
                Repeater {
                    model: root.model
                    delegate: Item {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property bool _sep:
                            !row.modelData || !!row.modelData.separator
                        readonly property string _label:
                            row.modelData
                            && row.modelData.label !== undefined
                            ? String(row.modelData.label) : ""
                        readonly property string _display:
                            root._displayLabel(row.index)
                        readonly property string _icon:
                            row.modelData
                            && row.modelData.icon !== undefined
                            ? String(row.modelData.icon) : ""
                        readonly property bool _empty:
                            !!row.modelData && !!row.modelData.empty
                        readonly property string _iconUrl:
                            row.modelData
                            && row.modelData.iconUrl !== undefined
                            ? String(row.modelData.iconUrl) : ""
                        readonly property string _detail:
                            row.modelData
                            && row.modelData.detail !== undefined
                            ? String(row.modelData.detail) : ""
                        readonly property bool _appRow:
                            row._iconUrl.length > 0
                            || row._detail.length > 0
                        readonly property bool _enabled:
                            root._enabledAt(row.index)
                        readonly property bool _current:
                            root.currentIndex === row.index
                        readonly property bool _narrow:
                            row.width < 220
                        readonly property int _labelX: row._narrow
                            ? (row._appRow ? 36 : 32)
                            : (row._appRow ? 44 : 38)
                        property bool _iconFailed: false
                        on_IconUrlChanged: row._iconFailed = false
                        width: parent.width
                        height: root._rowHeight(row.modelData)
                        Rectangle { // separator hairline, inset
                            visible: row._sep && !!row.modelData
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            height: 1; color: Theme.hairline
                        }
                        Rectangle { // GREY pill: hover, keyboard
                            // highlight, stronger while pressed;
                            // never the accent (Share grammar)
                            visible: !row._sep && !row._empty
                                && row._enabled
                                && (area.containsMouse || row._current
                                    || (root._spaceArmed
                                        && row._current))
                            anchors.fill: parent
                            anchors.leftMargin: 2
                            anchors.rightMargin: 2
                            radius: 7
                            color: area.pressed
                                || (root._spaceArmed && row._current)
                                ? Qt.rgba(Theme.text.r, Theme.text.g,
                                          Theme.text.b, 0.16)
                                : Theme.popoverRowHover
                        }
                        Image { // installed app's real artwork
                            visible: !row._sep && !row._empty
                                     && row._iconUrl.length > 0
                                     && !row._iconFailed
                            x: 8; width: 26; height: 26
                            anchors.verticalCenter: parent.verticalCenter
                            source: row._iconUrl
                            sourceSize.width: 52
                            sourceSize.height: 52
                            fillMode: Image.PreserveAspectFit
                            smooth: true; asynchronous: true
                            opacity: row._enabled ? 1
                                       : Theme.menuDisabledOpacity
                            onStatusChanged:
                                if (status === Image.Error)
                                    row._iconFailed = true
                        }
                        GlassIcon { // glyph fallback: no artwork
                            // file, or artwork failed to load (F9)
                            visible: !row._sep && !row._empty
                                     && (row._iconUrl.length === 0
                                         || row._iconFailed)
                                     && row._icon.length > 0
                            x: row._appRow ? 12 : 10
                            width: row._appRow ? 22 : 18
                            height: row._appRow ? 22 : 18
                            anchors.verticalCenter: parent.verticalCenter
                            name: row._icon
                            opacity: row._enabled ? 0.72
                                       : Theme.menuDisabledOpacity
                            color: Theme.text
                        }
                        Rectangle { // dot fallback, never blank
                            visible: !row._sep && !row._empty
                                     && (row._iconUrl.length === 0
                                         || row._iconFailed)
                                     && row._icon.length === 0
                            x: 16; width: 5; height: 5; radius: 2.5
                            anchors.verticalCenter: parent.verticalCenter
                            opacity: row._enabled ? 0.5 : 0.3
                            color: Theme.text
                        }
                        Text {
                            visible: !row._sep && !row._empty
                            x: row._labelX
                            // Detail is capped first; the label
                            // always keeps a usable minimum (F6/F8)
                            width: Math.max(40, parent.width - x - 8
                                   - (detailText.visible
                                      ? detailText.width + 10 : 0))
                            anchors.verticalCenter: parent.verticalCenter
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: row._display
                            opacity: row._enabled ? 1
                                       : Theme.menuDisabledOpacity
                            color: Theme.text
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                        }
                        Text { id: detailText
                            visible: !row._sep && !row._empty
                                     && row._detail.length > 0
                                     && row.width >= 200
                            anchors.right: parent.right
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth,
                                            parent.width * 0.38)
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: row._detail; color: Theme.muted
                            font.family: Theme.font
                            font.pixelSize: Theme.subhead
                        }
                        Column { // honest empty state
                            visible: row._empty
                            x: 12; width: parent.width - 24
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2
                            Text { width: parent.width
                                   wrapMode: Text.Wrap
                                   textFormat: Text.PlainText
                                   text: row._label; color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   font.weight: Font.DemiBold }
                            Text { width: parent.width
                                   wrapMode: Text.Wrap
                                   visible: row._detail.length > 0
                                   textFormat: Text.PlainText
                                   text: row._detail
                                   color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead }
                        }
                        MouseArea {
                            id: area
                            anchors.fill: parent
                            // All buttons claimed on the panel:
                            // right/middle swallow, never fall
                            // through to content behind (F5).
                            // Inert once closing, so a click in
                            // the exit fade cannot re-fire (F5).
                            acceptedButtons: Qt.LeftButton
                                | Qt.RightButton | Qt.MiddleButton
                            enabled: root.shown
                            hoverEnabled: row._enabled && root.shown
                            cursorShape: Qt.ArrowCursor
                            onEntered:
                                if (row._enabled)
                                    root.currentIndex = row.index
                            onClicked: mouse => {
                                if (mouse.button === Qt.LeftButton
                                        && row._enabled)
                                    root.activate(row.index)
                            }
                        }
                        Accessible.role: row._sep
                            ? Accessible.Separator
                            : row._empty ? Accessible.StaticText
                                         : Accessible.MenuItem
                        Accessible.ignored: row._sep
                        Accessible.focusable: row._enabled
                        Accessible.name: row._empty
                            ? [row._label, row._detail]
                                .filter(s => s.length > 0).join(", ")
                            : row._display
                        Accessible.description: row._sep
                            || row._empty ? ""
                            : [row._detail,
                               row._enabled ? "" : qsTr("Disabled")]
                                .filter(s => s.length > 0).join(", ")
                        Accessible.onPressAction:
                            if (row._enabled) root.activate(row.index)
                    }
                }
            }
        }
        GlassScrollBar {
            target: rowsFlick
            anchors.right: parent.right
            anchors.rightMargin: -4
            y: root._headerH
            height: rowsFlick.height
        }
    }
}
