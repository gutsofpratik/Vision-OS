import QtQuick
// THE hide/show sidebar button (Pratik Dec 23: the old icon was
// ugly everywhere and every app hand-rolled its own). One shared
// component: mac sidebar.left glyph (assets sidebar.svg), quiet
// at rest (no selected slab - the mac frames f-0232/f-1486 show
// no toggle at all, so ours stays near-invisible; the sidebar
// itself is the state cue), hover pill, pressed fill + scale,
// tooltip naming the ACTION.
// Usage: GlassSidebarToggle { sidebarOpen: win.sidebarOpen
//                              onToggled: win.sidebarOpen = !win.sidebarOpen }
// Wrap in GlassGroup when it stands alone in a toolbar; drop it
// bare into an existing group otherwise. Do not set onClicked
// (it would replace the internal handler) - use onToggled.
// Callers with a specific sidebar (Calendar/Calculator) override
// toolTip only; the AT name follows that same text, so label,
// tooltip and Accessible.name never disagree (batch357 F2).
// The name is the action ("Hide Sidebar", button) - NOT a
// checkable state, which announced the contradiction
// "Hide Sidebar, checked".
GlassIconButton {
    id: root
    property bool sidebarOpen: true
    readonly property string actionLabel: root.sidebarOpen
        ? qsTr("Hide Sidebar") : qsTr("Show Sidebar")
    signal toggled()
    icon: "sidebar"
    // 18, not 17: the sidebar glyph's ink is wider than tall
    // (12.4x10 in its 16 box), so 17 reads small next to round
    // toolbar glyphs; 18 matches their optical weight.
    glyphSize: 18
    label: root.actionLabel
    selected: false
    Accessible.checkable: false
    Accessible.name: root.toolTip.length > 0 ? root.toolTip
                                              : root.actionLabel
    onClicked: root.toggled()
}
