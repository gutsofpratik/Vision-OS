import QtQuick
import QtQuick.Window
// Liquid Glass panel (batch1142, Testing1139 F1-F10): frosted
// fill + hairline, nothing painted. Dec 26 verdict stands: no
// sheen/glow/specular fake rim; real refraction is the KWin
// compositor effect cross-window; with no in-window backdrop blur
// the default fill is Theme.panelGlass frost (charcoal dark /
// milky light, firmer as Clear -> Tinted) instead of clear
// glass that ghosted sharp text through floating menus and
// banners (video 08:10 menus read clean). In-flow cards
// override color (grouped/capsule) as before.
// Item root (was Rectangle): radius clamps to half the short
// side without breaking caller `radius: height / 2` bindings,
// border defaults to Theme.hairlineWidth / panelHairline
// (Increase Contrast thickens, Reduce Transparency firms),
// and the fill quiets in an inactive window, content held.
// Callers: border.width 1 / border.color Theme.hairline on a
// panel defeat that -- use the defaults (guard-tested).
Item {
    id: root
    default property alias content: contentHolder.data
    property alias color: fill.color
    property alias border: fill.border
    property real radius: Theme.radiusPanel
    clip: true // children never poke past the panel bounds
    activeFocusOnTab: false
    // Decorative grouping is AT-transparent; a caller that
    // labels the panel (AlertMessage banner, PopupMenu) speaks.
    Accessible.ignored: Accessible.name.length === 0
                        && Accessible.role === Accessible.NoRole
    readonly property bool _windowActive:
        !Window.window || Window.window.active
    Rectangle {
        id: fill
        anchors.fill: parent
        antialiasing: true
        radius: Math.max(0, Math.min(root.radius, root.width / 2, root.height / 2))
        color: Theme.panelGlass
        // Inactive window: material flattens/dims, text held.
        opacity: root._windowActive ? 1 : 0.72
        border.width: Theme.hairlineWidth
        border.color: Theme.panelHairline
        Accessible.ignored: true
    }
    // Floating panels (z > 0: menus, banners, confirms, pills)
    // absorb clicks/wheel on their empty surface so nothing
    // beneath activates or scrolls; in-flow cards (z 0) let
    // wheel reach the page scroller. Child controls sit above
    // this and keep their own input; no focus is taken.
    MouseArea {
        anchors.fill: parent
        enabled: root.z > 0
        acceptedButtons: Qt.LeftButton | Qt.RightButton
                         | Qt.MiddleButton
        onWheel: function(wheel) { wheel.accepted = true }
        Accessible.ignored: true
    }
    Item { id: contentHolder; anchors.fill: parent }
}
