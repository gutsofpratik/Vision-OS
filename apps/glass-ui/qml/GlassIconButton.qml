pragma ComponentBehavior: Bound
import QtQuick
// Icon-first toolbar button: drawn glyph, hover fill (80 ms), press
// scale 0.98 (0 under Reduce Motion), instant focus ring, keyboard
// Space/Return. Geometry on grid: 34x28 r14, glyph 17.
Rectangle {
    id: root
    property string icon: "search"
    property string label: ""
    property bool selected: false
    property bool enabled: true
    signal clicked()
    readonly property bool _focused: root.activeFocus && root.enabled
    readonly property bool _pressed: root.enabled && area.pressed
    implicitWidth: Theme.iconButtonW; implicitHeight: Theme.iconButtonH
    radius: Theme.radiusCard
    // Disabled: glyph drops to Theme.disabledText, selection fill to
    // the grey capsule — no blanket opacity (0.35 put the glyph at
    // ~3.2:1 dark / ~2.2:1 light against the body).
    scale: root._pressed && !Theme.reduceMotion ? Theme.pressScaleIcon : 1
    color: !root.enabled ? (root.selected ? Theme.disabledCapsule : "transparent")
         : root.selected ? Theme.selection
         : (area.containsMouse ? Theme.hover : "transparent")
    border.color: root._focused ? Theme.accent : "transparent"
    border.width: root._focused ? 2 : 0
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on scale { enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    activeFocusOnTab: root.enabled
    Keys.onPressed: event => {
        if (!root.enabled) return
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter) {
            root.clicked(); event.accepted = true
        }
    }
    GlassIcon { x: (root.width - Theme.iconGlyph) / 2
                y: (root.height - Theme.iconGlyph) / 2; name: root.icon
                weight: root.selected ? "fill" : "bold"
                width: Theme.iconGlyph; height: Theme.iconGlyph
                color: !root.enabled ? Theme.disabledText
                     : root.selected ? Theme.accentText : Theme.text }
    MouseArea { id: area; width: root.width; height: root.height
                hoverEnabled: root.enabled // no hover delivery while disabled
                enabled: root.enabled
                onClicked: { if (!root.activeFocus) root.forceActiveFocus(); root.clicked() } }
    Accessible.role: Accessible.Button; Accessible.name: root.label
    Accessible.onPressAction: if (root.enabled) root.clicked()
}
