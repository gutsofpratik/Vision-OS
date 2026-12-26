import QtQuick
// One grouped-list row: optional icon + label + optional detail
// left, control(s) right, hairline separator (suppressed on the
// last row via `last`). This is the ONLY grouped-row grammar:
// Mirroring's old private Row2 duplicated it minus the hairline,
// last-row suppression, arrow nav and elide rules (batch474 F3),
// so icon support lives here and every app shares one row.
// macOS grouped rows act on the whole row: a left click on the
// icon/label/detail forwards to the slotted control (toggle
// flips, button clicks, drag-off cancels), right/middle clicks
// are swallowed, and the wheel is swallowed unless an ancestor
// Flickable owns scrolling. The detail reaches AT as the
// control's Accessible.description; icon/label/detail are
// decorative (ignored) so the control name+detail announce once.
Item {
    id: root
    property string icon: ""
    property string label: ""; property string detail: ""; property bool last: false
    default property alias control: controlSlot.children
    readonly property bool isSettingsRow: true
    readonly property bool _hasIcon: root.icon.length > 0
    readonly property bool _hasLabel: root.label.length > 0
    readonly property bool _hasDetail: root.detail.length > 0
    readonly property bool _empty: !root._hasIcon && !root._hasLabel
                                   && !root._hasDetail
    readonly property bool _rtl: root.LayoutMirroring.enabled
    // Icon rows inset the text column past the glyph (Mirroring
    // grammar: glyph x16, text x52); plain rows keep rowInset.
    readonly property int _inset: root._hasIcon ? 52 : Theme.rowInset
    // Below this width the control stacks under the text instead
    // of crushing the label column to nothing (batch474 F4).
    readonly property bool _stacked: root.width > 0 && root.width < 300
                                     && controlSlot.width > 0
                                     && (root._hasLabel || root._hasDetail)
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
    // Dimmed when the row is disabled or every visible slotted
    // control is disabled (Start Mirroring / Send File… read
    // available at full strength before, batch474 F5). Refreshed
    // from control enabled/visible changes in _refresh().
    property bool _controlsDimmed: false
    property var _hooked: []
    readonly property bool _dimmed: !root.enabled || root._controlsDimmed

    function _firstFocusable(item) {
        if (!item) return null
        if (item.activeFocusOnTab && item.visible && item.opacity > 0
                && item.enabled !== false)
            return item
        var kids = item.children
        for (var i = 0; i < kids.length; ++i) {
            var hit = root._firstFocusable(kids[i])
            if (hit) return hit
        }
        return null
    }
    // The control a whole-row click acts on: first visible
    // slotted item that can take focus or be activated.
    function _primaryControl() {
        var kids = controlSlot.children
        for (var i = 0; i < kids.length; ++i) {
            var c = kids[i]
            if (c.visible && (c.activeFocusOnTab !== undefined
                              || typeof c.clicked === "function"
                              || typeof c.toggled === "function"))
                return c
        }
        return null
    }
    function _refresh() {
        var kids = controlSlot.children
        var anyVisible = false, anyEnabled = false
        for (var i = 0; i < kids.length; ++i) {
            var c = kids[i]
            if (!c.visible) continue
            anyVisible = true
            if (c.enabled !== false) anyEnabled = true
            // Detail -> AT description, label -> name when the
            // control has none, so call sites inherit both.
            if (root._hasDetail)
                c.Accessible.description = root.detail
            if (root._hasLabel && !c.Accessible.name)
                c.Accessible.name = root.label
            c.Accessible.ignored = root.opacity <= 0
            if (root._hooked.indexOf(c) < 0) {
                root._hooked.push(c)
                c.enabledChanged.connect(root._refresh)
                c.visibleChanged.connect(root._refresh)
            }
        }
        root._controlsDimmed = anyVisible && !anyEnabled
    }
    onLabelChanged: root._refresh()
    onDetailChanged: root._refresh()
    onOpacityChanged: root._refresh()
    Component.onCompleted: root._refresh()

    // Arrow nav: Up/Down from a focused control (keys the control
    // does not consume propagate here) moves to the same control
    // slot of the neighbouring row, skipping rows with no
    // focusable control (disabled / info-only) instead of
    // dead-ending on them (batch138). Rows are not Tab stops.
    // Returns true only when focus actually moved.
    function _moveRow(dir) {
        if (!root.parent) return false
        var kids = root.parent.children
        var i = dir < 0 ? kids.length - 1 : 0
        var seenSelf = false
        for (; dir < 0 ? i >= 0 : i < kids.length; i += dir) {
            var c = kids[i]
            if (c === root) { seenSelf = true; continue }
            if (!seenSelf || !c.isSettingsRow || !c.visible
                    || c.opacity <= 0)
                continue
            var target = c._firstFocusable(c)
            if (target) { target.forceActiveFocus(); return true }
        }
        return false
    }
    // One key handler (was two).
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Up) {
            if (root._moveRow(-1)) event.accepted = true
        } else if (event.key === Qt.Key_Down) {
            if (root._moveRow(1)) event.accepted = true
        }
    }
    width: parent ? parent.width : 520
    implicitHeight: root._empty && controlSlot.width === 0 ? 0
        : root._stacked ? root._baseH + controlSlot.height + 8
        : Math.max(root._baseH, controlSlot.height + 12)

    // Whole-row activation under the texts/control: the control's
    // own MouseArea sits above and wins its area; everywhere else
    // in the row this forwards. preventStealing stays off so a
    // Flickable pane can still steal a drag into a scroll (the
    // click then cancels, like drag-off).
    MouseArea {
        id: rowArea
        anchors.fill: parent
        z: -1
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        enabled: root.opacity > 0
        onClicked: mouse => {
            if (mouse.button !== Qt.LeftButton) return
            var c = root._primaryControl()
            if (!c || c.enabled === false || root.opacity <= 0) return
            Theme.noteMouseFocus()
            if (typeof c.forceActiveFocus === "function")
                c.forceActiveFocus()
            if (typeof c.toggled === "function" && c.on !== undefined)
                c.toggled(!c.on)
            else if (typeof c.clicked === "function")
                c.clicked()
        }
        onWheel: wheel => {
            // Swallow the wheel over the row, unless an ancestor
            // Flickable owns scrolling — then let it scroll.
            var p = root.parent
            while (p) {
                if (p.contentY !== undefined && p.flick !== undefined)
                    return
                p = p.parent
            }
            wheel.accepted = true
        }
    }
    GlassIcon { visible: root._hasIcon
                name: root._hasIcon ? root.icon : ""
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
           visible: root._hasLabel
           x: root._textX; y: root._textY; width: root._textW
           horizontalAlignment: Text.AlignLeft // LayoutMirroring flips it under RTL
           text: root._hasLabel ? root.label : ""
           color: root._dimmed ? Theme.disabledText : Theme.text
           font.family: Theme.font
           font.pixelSize: Theme.fontSize; elide: Text.ElideRight
           maximumLineCount: 1
           Accessible.ignored: true }
    Text { id: detailText
           visible: root._hasDetail
           x: root._textX; width: root._textW
           y: root._textY + root._labelH
              + (root._hasLabel ? 1 : 0)
           horizontalAlignment: Text.AlignLeft // LayoutMirroring flips it under RTL
           text: root._hasDetail ? root.detail : ""
           color: root._dimmed ? Theme.disabledGlyph : Theme.muted
           font.family: Theme.font; font.pixelSize: Theme.subhead
           wrapMode: Text.Wrap; maximumLineCount: 2
           elide: Text.ElideRight
           Accessible.ignored: true }
    // Row slot: visible-only width, 8px between controls, no
    // overlap and no dead slot for hidden children (F6). An
    // opacity-0 row gates its controls off entirely.
    Row { id: controlSlot
          x: root._stacked
             ? (root._rtl ? root.width - Theme.rowInset - width
                          : root._inset)
             : (root._rtl ? Theme.rowInset
                          : root.width - Theme.rowInset - width)
          y: root._stacked ? root._baseH + 4
                           : Math.max(0, (root.height - height) / 2)
          spacing: 8
          enabled: root.opacity > 0
          onChildrenChanged: root._refresh() }
    // Separator: inset to the text/control columns, mirrored
    // under RTL, suppressed on the last row.
    Rectangle { visible: !root.last
        x: root._rtl ? Theme.rowInset : root._inset
        y: root.height - Theme.hairlineWidth
        width: Math.max(0, root.width - root._inset - Theme.rowInset)
        height: Theme.hairlineWidth; color: Theme.separator }
    // Truncated label/detail stays readable on hover.
    GlassTooltip {
        text: detailText.truncated ? root.detail
            : labelText.truncated ? root.label : ""
        shown: rowArea.containsMouse
               && (detailText.truncated || labelText.truncated) }
}
