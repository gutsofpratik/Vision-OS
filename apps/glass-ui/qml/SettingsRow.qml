import QtQuick
import QtQuick.Layouts
// One grouped-list row: optional icon + label + optional detail
// left, control(s) right, hairline separator between rows. This
// is the ONLY grouped-row grammar (batch474 F3): Mirroring's old
// private Row2 duplicated it minus hairline/arrow/elide rules,
// so icon support lives here and every app shares one row.
// macOS grouped rows act on the whole row: a left click on the
// icon/label/detail forwards to the primary slotted control
// (toggle flips, button clicks, segmented cycles, drag-off
// cancels, drag back on re-arms), right/middle clicks fall
// through to the pane, and the wheel scrolls an ancestor
// Flickable that can actually scroll. batch1192 (Testing
// batch1189 F1-F10): AT stamps touch only the primary control
// and never destroy its own name/description bindings, value
// rows announce label+value instead of stealing focus, arrows
// walk the whole pane across section cards, and separator/last
// is derived from visible siblings, not caller bookkeeping.
// The row paints no resting fill: it inherits the GroupedSection
// glass, so Clear stays truly clear and Tinted stays charcoal
// (dark) / milky (light) via the panel, never a row slab.
Item {
    id: root
    property string icon: ""
    property string label: ""; property string detail: ""; property bool last: false
    default property alias control: controlSlot.children
    readonly property bool isSettingsRow: true
    // Trim-aware presence (F6): whitespace-only label/detail/icon
    // is empty, reserving no height and no AT name of spaces.
    readonly property string _label: root.label.trim()
    readonly property string _detail: root.detail.trim()
    readonly property string _iconName: root.icon.trim()
    readonly property bool _hasLabel: root._label.length > 0
    readonly property bool _hasDetail: root._detail.length > 0
    // Unknown icon name collapses the inset instead of leaving
    // 52px of dead space beside a magenta glyph (F6); GlassIcon
    // still warns once so the name gets fixed at the call site.
    readonly property bool _hasIcon: root._iconName.length > 0
                                     && rowIcon.known
    readonly property bool _iconOnly: root._hasIcon && !root._hasLabel
    readonly property bool _empty: !root._hasIcon && !root._hasLabel
                                   && !root._hasDetail
    // Mirroring enabled on an ancestor without childrenInherit
    // still mirrors this row (F8); children inherit from here.
    function _ancestorRtl() {
        for (var p = root; p; p = p.parent)
            if (p.LayoutMirroring && p.LayoutMirroring.enabled)
                return true
        return false
    }
    readonly property bool _rtl: root._ancestorRtl()
    LayoutMirroring.childrenInherit: true
    // Icon rows inset the text column past the glyph (Mirroring
    // grammar: glyph x16, text x52); plain rows keep rowInset.
    readonly property int _inset: root._hasIcon ? 52 : Theme.rowInset
    // Stack the control under the text when the remaining label
    // column would crush below a readable width, not only below
    // a fixed 300px row width (F7: 300-420px segmented rows hid
    // the label entirely).
    readonly property real _textWUnstacked: root.width - root._inset
        - Theme.rowInset - controlSlot.width - Theme.space12
    readonly property bool _stacked: root.width > 0
                                     && controlSlot.width > 0
                                     && (root._hasLabel || root._hasDetail)
                                     && (root.width < 300
                                         || root._textWUnstacked < 80)
    readonly property real _textW: Math.max(0, root.width - root._inset
        - Theme.rowInset
        - (root._stacked ? 0 : controlSlot.width + Theme.space12))
    readonly property real _textX: root._rtl
        ? root.width - root._inset - root._textW : root._inset
    readonly property real _labelH: root._hasLabel ? labelText.implicitHeight : 0
    readonly property real _detailH: root._hasDetail ? detailText.implicitHeight : 0
    readonly property real _textBlockH: root._labelH + root._detailH
        + (root._hasLabel && root._hasDetail ? 1 : 0)
    // Detail wraps to at most two lines then elides (tooltip on
    // hover), so a long explanation can never grow the row
    // without bound; one-line rows keep the canonical heights.
    readonly property real _baseH: root._empty && controlSlot.width === 0 ? 0
        : Math.max(root._hasIcon ? 56 : 0,
                   root._hasDetail ? Theme.rowHeightDetail : Theme.rowHeight,
                   root._textBlockH + 16)
    readonly property real _areaH: root._stacked ? root._baseH : root.height
    readonly property real _textY: Math.max(0,
        (root._areaH - root._textBlockH) / 2)
    // Dimmed when the row is disabled or no activatable slotted
    // control is enabled (F9: from the activatable set, nested
    // included, not only direct children; value rows never dim).
    // Refreshed from control enabled/visible changes in _refresh().
    property bool _controlsDimmed: false
    property bool _hasPrimary: false
    property bool _detailCarried: false
    property bool _derivedLast: true
    property var _hooked: []
    property var _hookedSiblings: []
    property var _hookedParent: null
    property var _restoredName: null
    // Tracked AT stamps (F1): only values WE wrote are updated
    // or cleared, so a control's own name/description binding is
    // never silently destroyed or left stale on a reused row.
    property var _stampedName: null   // {item, value}
    property var _stampedDesc: null
    property real _lastActivate: 0
    property var _lastActivateItem: null
    readonly property bool _dimmed: !root.enabled || root._controlsDimmed
    clip: true // explicit short height clips, never overlaps (F7)
    Layout.fillWidth: true
    // An animated, width-dependent implicitHeight is a preferred size.
    // Feeding it back as the layout minimum recurses on narrow sidebars.
    Layout.minimumHeight: root._empty && controlSlot.width === 0 ? 0
        : root._hasDetail ? Theme.rowHeightDetail : Theme.rowHeight

    function _chainLive(item) {
        for (var p = item; p; p = p.parent) {
            if (p.visible === false || p.opacity <= 0
                    || p.enabled === false)
                return false
        }
        return true
    }
    function _firstFocusable(item) {
        if (!item || !root._chainLive(item)) return null
        if (item.activeFocusOnTab && item.enabled !== false)
            return item
        var kids = item.children
        for (var i = 0; i < kids.length; ++i) {
            var hit = root._firstFocusable(kids[i])
            if (hit) return hit
        }
        return null
    }
    // Actually activatable (F2): toggle/button/segmented/slider/
    // text field by their signal+state shape. A decorative or
    // value Text has none of these and is never primary, so a
    // Statistics value row can neither fire nor steal focus.
    function _isActivatable(c) {
        if (!c) return false
        return (typeof c.toggled === "function" && c.on !== undefined)
            || typeof c.clicked === "function"
            || (typeof c.changed === "function" && c.options !== undefined)
            || (typeof c.moved === "function" && c.from !== undefined)
            || (typeof c.accepted === "function" && c.text !== undefined)
    }
    // Segmented/slider own Accessible.description (selected value
    // / value text); stamping detail over it destroyed that
    // binding (F1). Their detail is announced via detailText.
    function _ownsDescription(c) {
        return (typeof c.changed === "function" && c.options !== undefined)
            || (typeof c.moved === "function" && c.from !== undefined)
    }
    function _findActivatable(item, enabledOnly) {
        var kids = item.children
        for (var i = 0; i < kids.length; ++i) {
            var c = kids[i]
            if (root._isActivatable(c)) {
                if (c.visible && c.opacity > 0 && root._chainLive(c)
                        && (!enabledOnly || c.enabled !== false))
                    return c
                continue // never descend into a control's internals
            }
            var hit = root._findActivatable(c, enabledOnly)
            if (hit) return hit
        }
        return null
    }
    // The control a whole-row click acts on: first visible,
    // opaque, enabled activatable control; a disabled first
    // control no longer dead-ends the row (F2).
    function _primaryControl() {
        if (!root.visible || root.opacity <= 0 || !root.enabled)
            return null
        return root._findActivatable(controlSlot, true)
    }
    function _ownName(c) {
        if (c.accessibleName !== undefined && c.accessibleName.length > 0)
            return c.accessibleName
        if (c.label !== undefined && c.label.length > 0)
            return c.label
        return ""
    }
    function _clearStamp(which) {
        var s = which === "name" ? root._stampedName : root._stampedDesc
        if (!s) return
        // Only clear if the value is still ours.
        if (which === "name" && s.item.Accessible.name === s.value)
            s.item.Accessible.name = ""
        if (which === "desc" && s.item.Accessible.description === s.value)
            s.item.Accessible.description = ""
        if (which === "name") root._stampedName = null
        else root._stampedDesc = null
    }
    function _hook(c) {
        if (root._hooked.indexOf(c) >= 0) return
        root._hooked.push(c)
        c.enabledChanged.connect(root._refresh)
        c.visibleChanged.connect(root._refresh)
        c.opacityChanged.connect(root._refresh)
        // A control label arriving after our stamp must win (F1):
        // refresh restores its own name instead of the stamp.
        if (c.labelChanged !== undefined)
            c.labelChanged.connect(root._refresh)
        if (c.accessibleNameChanged !== undefined)
            c.accessibleNameChanged.connect(root._refresh)
    }
    function _unhook(c) {
        var i = root._hooked.indexOf(c)
        if (i >= 0) root._hooked.splice(i, 1)
        try { c.enabledChanged.disconnect(root._refresh) } catch (e) {}
        try { c.visibleChanged.disconnect(root._refresh) } catch (e) {}
        try { c.opacityChanged.disconnect(root._refresh) } catch (e) {}
        try {
            if (c.labelChanged !== undefined)
                c.labelChanged.disconnect(root._refresh)
        } catch (e) {}
        try {
            if (c.accessibleNameChanged !== undefined)
                c.accessibleNameChanged.disconnect(root._refresh)
        } catch (e) {}
        if (root._stampedName && root._stampedName.item === c)
            root._clearStamp("name")
        if (root._stampedDesc && root._stampedDesc.item === c)
            root._clearStamp("desc")
    }
    function _refresh() {
        if (!controlSlot) return // construction/teardown order
        // Unhook removed/reparented controls (F10): detached
        // controls stop receiving stamps and refresh calls.
        var present = []
        function collect(item) {
            var kids = item.children
            for (var i = 0; i < kids.length; ++i) {
                present.push(kids[i])
                if (!root._isActivatable(kids[i])) collect(kids[i])
            }
        }
        collect(controlSlot)
        for (var h = root._hooked.length - 1; h >= 0; --h)
            if (present.indexOf(root._hooked[h]) < 0)
                root._unhook(root._hooked[h])
        for (var i = 0; i < present.length; ++i)
            if (root._isActivatable(present[i])) root._hook(present[i])

        var anyActivatable = root._findActivatable(controlSlot, false)
        var primary = root._primaryControl()
        root._hasPrimary = primary !== null
        // A disabled action beside a readable value (Ignored
        // spellings count + disabled Clear) does not dim the row.
        var hasValue = false
        for (var v = 0; v < present.length; ++v)
            if (!root._isActivatable(present[v])
                    && present[v].text !== undefined
                    && present[v].visible && present[v].opacity > 0)
                hasValue = true
        root._controlsDimmed = anyActivatable !== null && primary === null
                               && !hasValue
                               && root.visible && root.opacity > 0

        // AT stamps: primary only, only when it has no own name,
        // cleared when label/detail clear (F1). Duplicate labels
        // among siblings get detail appended so AT can tell the
        // rows apart (F6); icon-only rows fall back to icon name.
        var nameWanted = root._hasLabel ? root._label
                         : root._iconOnly ? root._iconName : ""
        if (primary && nameWanted.length > 0
                && root._ownName(primary).length === 0) {
            if (root._hasDetail && root._isDuplicateLabel())
                nameWanted = nameWanted + ", " + root._detail
            if (!root._stampedName || root._stampedName.item !== primary
                    || root._stampedName.value !== nameWanted) {
                root._clearStamp("name")
                primary.Accessible.name = nameWanted
                root._stampedName = { item: primary, value: nameWanted }
            }
        } else {
            root._clearStamp("name")
            // Own name arrived after a stamp: restore it (the
            // stamp broke the binding; labelChanged re-follows).
            if (primary && root._ownName(primary).length > 0
                    && primary.Accessible.name !== root._ownName(primary)) {
                primary.Accessible.name = root._ownName(primary)
                root._restoredName = { item: primary,
                                       value: root._ownName(primary) }
            } else if (primary && nameWanted.length === 0
                       && root._restoredName
                       && root._restoredName.item === primary
                       && primary.Accessible.name
                          === root._restoredName.value) {
                // Own label cleared after a restore: the binding
                // is gone, so clear our restored value too (F1).
                primary.Accessible.name = ""
                root._restoredName = null
            }
        }
        root._detailCarried = false
        if (primary && root._hasDetail && !root._ownsDescription(primary)
                && (primary.Accessible.description.length === 0
                    || (root._stampedDesc
                        && root._stampedDesc.item === primary))) {
            if (!root._stampedDesc || root._stampedDesc.item !== primary
                    || root._stampedDesc.value !== root._detail) {
                root._clearStamp("desc")
                primary.Accessible.description = root._detail
                root._stampedDesc = { item: primary, value: root._detail }
            }
            root._detailCarried = true
        } else {
            root._clearStamp("desc")
        }
        // Hidden/faded row leaves the AT tree (F10). Button/text
        // field own Accessible.ignored via their _live binding;
        // writing it here would destroy that binding, so skip
        // controls that carry accessibleName/placeholder.
        if (anyActivatable
                && anyActivatable.accessibleName === undefined
                && anyActivatable.placeholder === undefined)
            anyActivatable.Accessible.ignored =
                !root.visible || root.opacity <= 0
        root._refreshDerivedLast()
    }
    function _isDuplicateLabel() {
        if (!root.parent || !root._hasLabel) return false
        var kids = root.parent.children
        for (var i = 0; i < kids.length; ++i)
            if (kids[i] !== root && kids[i].isSettingsRow
                    && kids[i].label !== undefined
                    && kids[i].label.trim() === root._label)
                return true
        return false
    }
    // Separator/last derived from visible siblings (F10): hiding
    // the last row moves suppression to the new last visible
    // row; showing a row after a last:true row restores the
    // mid-group hairline. Caller `last` is only a hint now.
    function _refreshDerivedLast() {
        if (!root.parent) { root._derivedLast = true; return }
        // Rows complete before later siblings exist; parent
        // childrenChanged is what re-derives last/duplicate.
        if (root._hookedParent !== root.parent) {
            root._hookedParent = root.parent
            root.parent.childrenChanged.connect(root._refresh)
        }
        var kids = root.parent.children
        var seenSelf = false, laterVisible = false
        for (var i = 0; i < kids.length; ++i) {
            var c = kids[i]
            if (root._hookedSiblings.indexOf(c) < 0 && c !== root) {
                root._hookedSiblings.push(c)
                c.visibleChanged.connect(root._refresh)
            }
            if (c === root) { seenSelf = true; continue }
            if (seenSelf && c.visible && c.opacity > 0
                    && (c.isSettingsRow || c.height > 0))
                laterVisible = true
        }
        root._derivedLast = !laterVisible
    }
    onParentChanged: root._refresh()
    onLabelChanged: root._refresh()
    onDetailChanged: root._refresh()
    onIconChanged: root._refresh()
    onEnabledChanged: root._refresh()
    onOpacityChanged: {
        root._refresh()
        if (root.opacity <= 0) root._relinquishFocus()
    }
    onVisibleChanged: {
        root._refresh()
        if (!root.visible) root._relinquishFocus()
    }
    Component.onCompleted: root._refresh()

    // Arrow nav walks the whole pane (F3): scope is the column
    // under the ancestor Flickable, so Down crosses GroupedSection
    // card borders and includes focusable non-row siblings (the
    // Mirror send-text field+button). Rows are not Tab stops.
    function _paneScope() {
        var scope = root.parent
        for (var p = root.parent; p && p.parent; p = p.parent) {
            if (p.parent.contentY !== undefined
                    && p.parent.flick !== undefined)
                return p
            scope = p
        }
        return scope
    }
    function _collectTargets(scope, out) {
        var kids = scope.children
        for (var i = 0; i < kids.length; ++i) {
            var c = kids[i]
            if (c === root) continue
            if (!c.visible || c.opacity <= 0) continue
            if (c.isSettingsRow) {
                var t = c._firstFocusable(c)
                if (t) out.push({ item: t,
                                  y: t.mapToItem(scope, 0, 0).y,
                                  x: t.mapToItem(scope, 0, 0).x })
                continue
            }
            if (c.activeFocusOnTab && c.enabled !== false
                    && root._chainLive(c)) {
                out.push({ item: c, y: c.mapToItem(scope, 0, 0).y,
                           x: c.mapToItem(scope, 0, 0).x })
                continue
            }
            root._collectTargets(c, out)
        }
    }
    function _targets() {
        var scope = root._paneScope()
        if (!scope) return []
        var out = []
        root._collectTargets(scope, out)
        out.sort(function(a, b) {
            return Math.abs(a.y - b.y) > 1 ? a.y - b.y
                 : root._rtl ? b.x - a.x : a.x - b.x
        })
        return out
    }
    function _moveRow(dir) {
        var scope = root._paneScope()
        if (!scope) return false
        var myY = root.mapToItem(scope, 0, 0).y
        var list = root._targets()
        var best = null
        for (var i = 0; i < list.length; ++i) {
            if (dir > 0 && list[i].y > myY + 1) { best = list[i]; break }
            if (dir < 0 && list[i].y < myY - 1) best = list[i]
        }
        if (best) { best.item.forceActiveFocus(); return true }
        return false
    }
    function _focusedDescendant(item) {
        if (item.activeFocus) return item
        var kids = item.children
        for (var i = 0; i < kids.length; ++i) {
            var hit = root._focusedDescendant(kids[i])
            if (hit) return hit
        }
        return null
    }
    // Hiding/fading a row whose control holds focus moves focus
    // to the next row (or previous), never leaves Space/Return
    // firing an invisible control (F10).
    function _relinquishFocus() {
        var focused = root._focusedDescendant(root)
        if (!focused) return
        if (root._moveRow(1) || root._moveRow(-1)) return
        focused.focus = false
    }
    // One key handler (was two). Modified Up/Down belong to the
    // focused control/window, never hijacked (F3).
    Keys.onPressed: event => {
        if (event.modifiers & (Qt.ControlModifier | Qt.AltModifier
                               | Qt.MetaModifier | Qt.ShiftModifier))
            return
        if (event.key === Qt.Key_Up) {
            if (root._moveRow(-1)) event.accepted = true
        } else if (event.key === Qt.Key_Down) {
            if (root._moveRow(1)) event.accepted = true
        } else if (event.key === Qt.Key_Home) {
            var first = root._targets()
            if (first.length > 0) {
                first[0].item.forceActiveFocus(); event.accepted = true
            }
        } else if (event.key === Qt.Key_End) {
            var lastList = root._targets()
            if (lastList.length > 0) {
                lastList[lastList.length - 1].item.forceActiveFocus()
                event.accepted = true
            }
        } else if (event.key === Qt.Key_Left
                   || event.key === Qt.Key_Right) {
            // Left/Right on a focused toggle set off/on (mac
            // switch grammar); segmented/slider accept their own.
            var c = root._primaryControl()
            if (c && typeof c.toggled === "function" && c.on !== undefined
                    && c.activeFocus) {
                var wantOn = (event.key === Qt.Key_Right) !== root._rtl
                if (c.on !== wantOn) c.toggled(wantOn)
                event.accepted = true
            }
        }
    }
    width: parent && parent.width > 0 ? parent.width : 520
    implicitWidth: 520
    implicitHeight: root._empty && controlSlot.width === 0 ? 0
        : root._stacked ? root._baseH + controlSlot.height + 8
        : Math.max(root._baseH, controlSlot.height + 12)
    // Label/detail changes ease the row height (F10), instant
    // under Reduce Motion.
    Behavior on implicitHeight {
        enabled: !Theme.reduceMotion
        NumberAnimation { duration: Theme.fadeMs }
    }

    function _cycleSegmented(c) {
        var opts = c.options
        if (!opts || opts.length === 0) return
        var idx = -1
        for (var i = 0; i < opts.length; ++i)
            if (String(opts[i].value) === String(c.value)) idx = i
        var next = (idx + 1) % opts.length
        if (typeof c._select === "function") c._select(next)
        else c.changed(String(opts[next].value))
    }
    function _activate() {
        var c = root._primaryControl()
        if (!c) return
        // Double-click single-fire guard (F4): a double-click on
        // a toggle row no longer flips twice / writes twice.
        var now = Date.now()
        if (root._lastActivateItem === c && now - root._lastActivate < 350)
            return
        root._lastActivate = now
        root._lastActivateItem = c
        Theme.noteMouseFocus()
        if (c.activeFocusOnTab) c.forceActiveFocus()
        if (typeof c.toggled === "function" && c.on !== undefined)
            c.toggled(!c.on)
        else if (typeof c.changed === "function"
                 && c.options !== undefined)
            root._cycleSegmented(c)
        else if (typeof c.clicked === "function")
            c.clicked()
        // Slider/text field: row click focuses only, never steps
        // a value or steals focus to a non-focusable value Text.
    }
    function _canScroll(p, dy) {
        if (p.interactive === false) return false
        var maxY = p.contentHeight - p.height
        if (maxY <= 0) return false
        return dy < 0 ? p.contentY < maxY - 1 : p.contentY > 1
    }
    // Whole-row activation under the texts/control: the control's
    // own MouseArea sits above and wins its area; everywhere else
    // in the row this forwards. Left button only, so right/middle
    // fall through to the pane context menu (F4). preventStealing
    // stays off so a Flickable pane can steal a drag into scroll.
    MouseArea {
        id: rowArea
        anchors.fill: parent
        z: -1
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        enabled: root.visible && root.opacity > 0
        property bool _pressArmed: false
        onPressed: mouse => { rowArea._pressArmed = true }
        onCanceled: rowArea._pressArmed = false
        // Release-inside activation (F4): press, drag off (wash
        // drops), drag back on (wash re-arms), release fires --
        // mac button tracking, including drag onto the control.
        onReleased: mouse => {
            var armed = rowArea._pressArmed && rowArea.containsMouse
            rowArea._pressArmed = false
            if (armed && mouse.button === Qt.LeftButton) root._activate()
        }
        onWheel: wheel => {
            var dy = wheel.angleDelta.y
            // Horizontal wheel passes through untouched (F5).
            if (Math.abs(wheel.angleDelta.x) > Math.abs(dy)) {
                wheel.accepted = false
                return
            }
            // Wheel over a slotted segmented/slider adjusts it
            // instead of being swallowed (F5).
            var c = root._primaryControl()
            if (c && (root._ownsDescription(c))) {
                var pt = c.mapFromItem(rowArea, wheel.x, wheel.y)
                if (pt.x >= 0 && pt.x <= c.width
                        && pt.y >= 0 && pt.y <= c.height) {
                    if (typeof c._step === "function")
                        c._step(dy < 0 ? 1 : -1)
                    else if (typeof c.moved === "function") {
                        var step = c.step > 0 ? c.step
                                   : (c.to - c.from) / 20
                        c.moved(Math.max(c.from, Math.min(c.to,
                            c.value + (dy < 0 ? step : -step))))
                    }
                    wheel.accepted = true
                    return
                }
            }
            // Defer only to a Flickable that can actually scroll
            // in this direction; a fitting/non-interactive one no
            // longer kills the wheel over the row (F5).
            var p = root.parent
            while (p) {
                if (p.contentY !== undefined && p.flick !== undefined
                        && root._canScroll(p, dy)) {
                    wheel.accepted = false
                    return
                }
                p = p.parent
            }
            wheel.accepted = true
        }
    }
    // Hover/press wash on actionable rows only (F4/F5): no
    // resting fill, so Clear/Tinted glass is untouched at rest.
    Rectangle {
        id: rowWash
        anchors.fill: parent
        z: -2
        color: rowArea.pressed && rowArea.containsMouse
               ? Theme.sidebarSelection : Theme.hover
        opacity: root._hasPrimary
                 && (rowArea.containsMouse || rowArea.pressed) ? 1 : 0
        Accessible.ignored: true
    }
    GlassIcon { id: rowIcon
                visible: root._hasIcon
                name: root._iconName
                size: 18
                x: root._rtl ? root.width - 16 - 18 : 16
                // Glyph aligns with the label line, not the row
                // centre, on tall detail rows (batch474 F8).
                y: root._hasLabel
                   ? root._textY + (root._labelH - 18) / 2
                   : Math.max(0, (root._areaH - 18) / 2)
                color: root._dimmed ? Theme.disabledGlyph : Theme.muted
                Accessible.ignored: true }
    Text { id: labelText
           textFormat: Text.PlainText // F6: never AutoText markup/img
           visible: root._hasLabel
           x: root._textX; y: root._textY; width: root._textW
           horizontalAlignment: root._rtl ? Text.AlignRight : Text.AlignLeft
           text: root._label
           color: root._dimmed ? Theme.disabledText : Theme.text
           font.family: Theme.font
           font.pixelSize: Theme.fontSize; elide: Text.ElideRight
           maximumLineCount: 1
           // Decorative only when a primary control carries the
           // name; value rows announce label, then value (F1).
           Accessible.ignored: root._hasPrimary }
    Text { id: detailText
           textFormat: Text.PlainText
           visible: root._hasDetail
           x: root._textX; width: root._textW
           y: root._textY + root._labelH
              + (root._hasLabel ? 1 : 0)
           horizontalAlignment: root._rtl ? Text.AlignRight : Text.AlignLeft
           text: root._detail
           // Disabled detail at disabledText strength (F9): the
           // explanation is often the reason the row is disabled
           // and was the least legible text on the card.
           color: root._dimmed ? Theme.disabledText : Theme.muted
           font.family: Theme.font; font.pixelSize: Theme.subhead
           wrapMode: Text.Wrap; maximumLineCount: 2
           elide: Text.ElideRight
           Accessible.ignored: root._detailCarried }
    // Row slot: visible-only width, 8px between controls, capped
    // to the row and clipped so many/wide controls never overflow
    // over the label column or off the card edge (F7). RTL order
    // mirrors, primary at the trailing edge (F8). An opacity-0
    // row gates its controls off entirely.
    Row { id: controlSlot
          layoutDirection: root._rtl ? Qt.RightToLeft : Qt.LeftToRight
          width: Math.min(implicitWidth,
                          Math.max(0, root.width - root._inset
                                   - Theme.rowInset))
          clip: true
          x: root._stacked
             ? (root._rtl ? root.width - root._inset - width
                          : root._inset)
             : (root._rtl ? Theme.rowInset
                          : root.width - Theme.rowInset - width)
          y: root._stacked ? root._baseH + 4
                           : Math.max(0, (root.height - height) / 2)
          spacing: 8
          enabled: root.visible && root.opacity > 0
          onChildrenChanged: root._refresh() }
    // Separator: inset to the text/control columns, mirrored
    // under RTL, suppressed on the derived last visible row and
    // at zero height (F6/F10). Hairline token, not the weaker
    // separator alpha, so it holds over busy Clear wallpaper (F9).
    Rectangle { visible: !root._derivedLast && root.height > 0
        x: root._rtl ? Theme.rowInset : root._inset
        y: root.height - Theme.hairlineWidth
        width: Math.max(0, root.width - root._inset - Theme.rowInset)
        height: Theme.hairlineWidth; color: Theme.hairline }
    // Truncated label/detail stays readable on hover, only while
    // the pointer is over the truncated text it describes (F5),
    // preferring the line under the pointer. Icon-only rows get
    // the icon/detail as their help tag (F6).
    readonly property bool _overText: rowArea.containsMouse
        && rowArea.mouseX >= root._textX
        && rowArea.mouseX <= root._textX + root._textW
        && rowArea.mouseY >= root._textY
        && rowArea.mouseY <= root._textY + root._textBlockH
    GlassTooltip { anchorPressed: rowArea.pressed
        text: root._iconOnly
              ? (root._hasDetail ? root._detail : root._iconName)
              : detailText.truncated
                && rowArea.mouseY > root._textY + root._labelH
                ? root._detail
                : labelText.truncated ? root._label
                : detailText.truncated ? root._detail : ""
        shown: (root._iconOnly && rowArea.containsMouse)
               || (root._overText
                   && (detailText.truncated || labelText.truncated)) }
}
