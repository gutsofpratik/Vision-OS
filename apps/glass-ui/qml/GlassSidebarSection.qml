import QtQuick
// Sidebar section header (f-0232 "Favorites"/"Locations"/
// "Tags", f-1486 group titles): small grey DemiBold, aligned
// with the row glyph column (column inset 10 + pill pad 10
// = header at 20 from the sidebar edge when leftPadding is
// the default 10 inside a 10-inset column). One component
// everywhere -- per-app header variants are what made the
// sidebars read non-Mac (Pratik Dec 23).
Text {
    property bool first: false
    color: Theme.muted
    // Disabled sidebar/window: header fades with the rows
    // (mac disabled grammar), not full-strength (testing384 F2).
    opacity: enabled ? 1 : 0.45
    font.family: Theme.font
    font.pixelSize: Theme.sidebarSectionSize
    font.weight: Font.DemiBold
    font.letterSpacing: 0.2
    // Symmetric leading/trailing inset: elided text keeps the
    // same 10px clearance at the trailing edge as the glyph
    // column at the leading edge (testing384 F3), and the pair
    // mirrors unchanged under RTL (F4).
    leftPadding: Theme.sidebarPad
    rightPadding: Theme.sidebarPad
    topPadding: first ? 4 : 16
    bottomPadding: 4
    // Explicit (not default) AlignLeft: Qt only mirrors an
    // explicitly-set alignment under LayoutMirroring, flipping
    // effectiveHorizontalAlignment to AlignRight in RTL; the
    // unset default stayed pinned left (testing384 F4). Do
    // NOT bind AlignRight on mirroring -- that double-flips
    // effective back to AlignLeft (verified harness probe).
    horizontalAlignment: Text.AlignLeft
    elide: Text.ElideRight
    width: parent ? parent.width : 196
    // Empty header collapses in-component (testing384 F1): no
    // 34px ghost gap and no unnamed AT node when a dynamic
    // section empties; call-site visible guards still win
    // where present, height:0 covers forced-visible cases.
    visible: text.length > 0
    height: text.length > 0 ? implicitHeight : 0
    Accessible.role: Accessible.StaticText
    Accessible.name: text
    Accessible.ignored: text.length === 0
}
