import QtQuick
// Sidebar section header (f-0232 "Favorites"/"Locations"/
// "Tags", f-1486 group titles): small grey DemiBold, aligned
// with the row glyph column (column inset 10 + pill pad 10
// = header at 20 from the sidebar edge when inset is the
// default 10 inside a 10-inset column). One component
// everywhere -- per-app header variants are what made the
// sidebars read non-Mac (Pratik Dec 23).
//
// Spacing contract (testing524 F3): first/compact drive
// topPadding here, in one place -- compact headers (the
// 2/2 pad copy-pasted through glass-text/notes/reminders)
// sit in Columns that already space sections, so first
// only trims the last 2px; roomy headers get 4 first /
// 16 later. A caller that overrides topPadding directly
// (Music, Settings) opts out of first -- do not set both.
// Callers must not set visible: an empty header collapses
// itself (F4), and a visible binding would replace that.
Text {
    id: root
    property bool first: false
    property bool compact: false
    // Glyph-column inset; mirrors to the trailing side in
    // RTL instead of staying a physical left pad (F2).
    property real inset: Theme.sidebarPad
    readonly property real _inset: isFinite(inset)
        ? Math.max(0, Math.min(inset, 64)) : Theme.sidebarPad
    readonly property real _topDefault: first
        ? (compact ? 0 : 4) : (compact ? 2 : 16)

    color: enabled ? Theme.muted : Theme.off
    font.family: Theme.font
    font.pixelSize: Theme.sidebarSectionSize
    font.weight: Font.DemiBold
    font.letterSpacing: 0.2
    // Labels are plain text: markup in a (translated) label
    // must render literally, never as rich text (F4).
    textFormat: Text.PlainText
    // Explicit AlignLeft/ElideRight: LayoutMirroring flips
    // both at render time in RTL (verified Qt 6.4 -- setting
    // AlignRight under mirroring renders left, the 524 bug
    // in reverse). Only the inset padding swaps sides.
    horizontalAlignment: Text.AlignLeft
    elide: Text.ElideRight
    leftPadding: LayoutMirroring.enabled ? 0 : _inset
    rightPadding: LayoutMirroring.enabled ? _inset : 0
    topPadding: _topDefault
    bottomPadding: compact ? 2 : 4
    width: parent ? parent.width : 196
    // Empty header collapses in-component (testing384 F1): no
    // 34px ghost gap and no unnamed AT node when a dynamic
    // section empties; call-site visible guards still win
    // where present, height:0 covers forced-visible cases.
    visible: text.length > 0
    height: text.length > 0 ? implicitHeight : 0
    Accessible.role: Accessible.StaticText
    Accessible.name: text
    Accessible.ignored: text.length === 0 || opacity === 0
        || !visible

    // Caller overrides are clamped, never trusted (F5): a
    // NaN/negative/huge padding or width otherwise poisons
    // the whole sidebar Column layout. Assigning here only
    // fires for out-of-range values, so valid bindings and
    // anchors are untouched.
    function _clampPad(value, fallback) {
        return isFinite(value)
            ? Math.max(0, Math.min(value, 64)) : fallback
    }
    // Deferred: reassigning padding inside its own change
    // handler leaves Text implicitHeight stuck at the bad
    // value (verified Qt 6.4); callLater lets it recompute.
    function _fixPad(name, fallback) {
        if (_clampPad(root[name], fallback) !== root[name])
            Qt.callLater(function() {
                root[name] = _clampPad(root[name], fallback)
            })
    }
    onTopPaddingChanged: _fixPad("topPadding", _topDefault)
    onBottomPaddingChanged: _fixPad("bottomPadding",
                                     compact ? 2 : 4)
    onLeftPaddingChanged: _fixPad("leftPadding",
        LayoutMirroring.enabled ? 0 : _inset)
    onRightPaddingChanged: _fixPad("rightPadding",
        LayoutMirroring.enabled ? _inset : 0)
    onWidthChanged: {
        if (!isFinite(width))
            width = parent ? parent.width : 196
        else if (width < 0)
            width = 0
        else if (parent && parent.width > 0
                 && width > parent.width)
            width = parent.width
    }
    onHeightChanged: {
        // Deferred + implicit-guarded: assigning height in
        // its own handler (or binding height to implicit)
        // leaves Text implicitHeight stuck at a bad padding
        // value (verified Qt 6.4).
        if ((!isFinite(height) || height < 0
                || height > Math.max(64, implicitHeight))
                && isFinite(implicitHeight) && implicitHeight >= 0)
            Qt.callLater(function() {
                if (!isFinite(height) || height < 0
                        || height > Math.max(64, implicitHeight))
                    height = implicitHeight
            })
    }
}
