import QtQuick
import QtQuick.Window
// In-pane section/field label (11px DemiBold muted above
// grouped content): one component everywhere -- Calendar,
// Reminders, Translate and Notes each carried a private copy
// and three of the four overflowed instead of eliding, none
// was exposed to assistive tech, and markup in the text was
// rendered (testing batch509 F1-F4, frontend batch512).
// Distinct from GlassSidebarSection (sidebar header with its
// own padding/size); this is the content-pane label.
// batch1152 (testing1149 F1-F10): RTL single-flip, legible
// disabled ink wired at call sites, empty collapse, elide
// tooltip, Heading/live AT, label-click focus, spacing
// contract, single-line clamp, override clamps, inactive
// quieting. Callers must not set visible (empty collapses
// itself, GlassSidebarSection contract).
Text {
    id: root
    // Form-label grammar (F6): set only where a field/control
    // exists below; click focuses it, macOS-style. No target
    // means no button is accepted at all, so right/middle/
    // double/drag fall through to the sheet beneath.
    property Item focusTarget: null
    // Section labels are headings for AT navigation (F5);
    // pure field labels opt out with heading: false.
    property bool heading: true
    // Count labels announce changes (F5; QtQuick has no
    // Accessible.liveRegion, announce is the pattern).
    property bool live: false
    property string description: ""
    // F8: control chars/newlines from translated or
    // arg-substituted text never grow the label or reach AT
    // raw; the AT/tooltip string is single-line and capped.
    readonly property string _clean: text
        .replace(/[\u0000-\u001f\u007f]+/g, " ")
        .replace(/ {2,}/g, " ").trim()
    readonly property bool _empty: _clean.length === 0
    readonly property bool _windowActive:
        !root.Window.window || root.Window.window.active
    // F2: disabled ink stays legible (the old factor put
    // it at ~2.4:1 Light) and Increase Contrast lifts it with
    // muted instead of widening the gap. F10: an inactive
    // window quiets the label like macOS.
    readonly property real _inkAlpha: {
        var a = enabled ? Theme.muted.a
            : Theme.increaseContrast ? Theme.muted.a * 0.82
            : Theme.disabledText.a * 0.85
        return _windowActive ? a : a * 0.65
    }
    readonly property color _ink: enabled ? Theme.muted
        : Theme.disabledText

    width: parent ? parent.width : implicitWidth
    // F1: constant AlignLeft/ElideRight -- LayoutMirroring
    // already flips both at render in RTL (GlassSidebarSection
    // documents the verified Qt 6.4 behaviour); switching sides
    // here double-flipped every label.
    horizontalAlignment: Text.AlignLeft
    elide: Text.ElideRight
    maximumLineCount: 1
    wrapMode: Text.NoWrap
    // Label text is literal (qsTr, language/account names):
    // never let markup in it restyle or hide the label.
    textFormat: Text.PlainText
    color: Qt.rgba(_ink.r, _ink.g, _ink.b, _inkAlpha)
    font.family: Theme.font
    font.pixelSize: Theme.subhead
    font.weight: Font.DemiBold
    // F7: one spacing/tracking contract (sidebar headers use
    // the same 0.2 tracking); callers may still override
    // padding, clamped below.
    font.letterSpacing: 0.2
    bottomPadding: 2
    // F3: empty/whitespace labels collapse -- no ghost height
    // in the Column, no blank AT node.
    visible: !_empty
    height: _empty ? 0 : implicitHeight
    // Full text stays recoverable when elided (F4 tooltip
    // below for sighted users, Accessible.name for AT).
    Accessible.role: heading ? Accessible.Heading
                             : Accessible.StaticText
    Accessible.name: _clean.substring(0, 200)
    Accessible.description: description
    Accessible.ignored: _empty || opacity === 0 || !visible
    onTextChanged: if (live && !_empty)
                       Accessible.announce(_clean.substring(0, 200))

    MouseArea {
        id: hover
        anchors.fill: parent
        // Hover must work while the label is disabled (elided
        // tooltip); the click itself checks root.enabled.
        enabled: true
        hoverEnabled: true
        acceptedButtons: root.focusTarget && root.enabled
            ? Qt.LeftButton : Qt.NoButton
        cursorShape: root.focusTarget && root.enabled
            ? Qt.IBeamCursor : Qt.ArrowCursor
        onClicked: if (root.focusTarget)
                       root.focusTarget.forceActiveFocus()
    }
    // F4: macOS help tag, only when actually truncated.
    GlassTooltip { anchorPressed: hover.pressed
        text: root._clean
        shown: hover.containsMouse && root.truncated
    }

    // F9: caller overrides are clamped, never trusted
    // (GlassSidebarSection F5 pattern): a NaN/negative/huge
    // padding, width or height otherwise poisons the sheet
    // Column. Only out-of-range values are reassigned, so
    // valid bindings and anchors are untouched.
    function _clampPad(value, fallback) {
        return isFinite(value)
            ? Math.max(0, Math.min(value, 64)) : fallback
    }
    function _fixPad(name, fallback) {
        if (_clampPad(root[name], fallback) !== root[name])
            Qt.callLater(function() {
                root[name] = _clampPad(root[name], fallback)
            })
    }
    onTopPaddingChanged: _fixPad("topPadding", 0)
    onBottomPaddingChanged: _fixPad("bottomPadding", 2)
    onLeftPaddingChanged: _fixPad("leftPadding", 0)
    onRightPaddingChanged: _fixPad("rightPadding", 0)
    onWidthChanged: {
        if (!isFinite(width))
            width = parent ? parent.width : implicitWidth
        else if (width < 0)
            width = 0
        else if (parent && parent.width > 0
                 && width > parent.width)
            width = parent.width
    }
    onHeightChanged: {
        if ((!isFinite(height) || height < 0
                || height > Math.max(64, implicitHeight))
                && isFinite(implicitHeight) && implicitHeight >= 0)
            Qt.callLater(function() {
                if (!isFinite(height) || height < 0
                        || height > Math.max(64, implicitHeight))
                    height = _empty ? 0 : implicitHeight
            })
    }
}
