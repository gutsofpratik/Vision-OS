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
    font.family: Theme.font
    font.pixelSize: Theme.sidebarSectionSize
    font.weight: Font.DemiBold
    font.letterSpacing: 0.2
    leftPadding: Theme.sidebarPad
    topPadding: first ? 4 : 16
    bottomPadding: 4
    elide: Text.ElideRight
    width: parent ? parent.width : 196
    Accessible.role: Accessible.StaticText
    Accessible.name: text
}
