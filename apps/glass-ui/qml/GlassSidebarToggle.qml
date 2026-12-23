import QtQuick
// THE hide/show sidebar button (Pratik Dec 23: the old icon was
// ugly everywhere and every app hand-rolled its own). One shared
// component: mac sidebar.left glyph (assets sidebar.svg), quiet
// at rest (no selected slab - the mac frames f-0232/f-1486 show
// no toggle at all, so ours stays near-invisible), hover pill,
// pressed fill + scale, tooltip naming the ACTION.
// Usage: GlassSidebarToggle { sidebarOpen: win.sidebarOpen
//                              onToggled: win.sidebarOpen = !win.sidebarOpen }
// Wrap in GlassGroup when it stands alone in a toolbar; drop it
// bare into an existing group otherwise. Do not set onClicked
// (it would replace the internal handler) - use onToggled.
GlassIconButton {
    id: root
    property bool sidebarOpen: true
    signal toggled()
    icon: "sidebar"
    // 18, not 17: the sidebar glyph's ink is wider than tall
    // (12.4x10 in its 16 box), so 17 reads small next to round
    // toolbar glyphs; 18 matches their optical weight.
    glyphSize: 18
    label: root.sidebarOpen ? qsTr("Hide Sidebar")
                            : qsTr("Show Sidebar")
    selected: false
    Accessible.checkable: true
    Accessible.checked: root.sidebarOpen
    onClicked: root.toggled()
}
