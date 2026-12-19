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
    implicitWidth: Theme.iconButtonW; implicitHeight: Theme.iconButtonH
    radius: Theme.radiusCard
    // Disabled: glyph drops to Theme.disabledText, selection fill to
    // the grey capsule — no blanket opacity (0.35 put the glyph at
    // ~3.2:1 dark / ~2.2:1 light against the body).
    scale: area.pressed && root.enabled && !Theme.reduceMotion ? Theme.pressScaleIcon : 1
    color: !root.enabled ? (root.selected ? Theme.disabledCapsule : "transparent")
         : root.selected ? Theme.selection
         : (area.containsMouse ? Theme.hover : "transparent")
    border.color: root.activeFocus && root.enabled ? Theme.accent : "transparent"
    border.width: root.activeFocus && root.enabled ? 2 : 0
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on scale { enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    activeFocusOnTab: root.enabled
    Keys.onSpacePressed: if (root.enabled) root.clicked()
    Keys.onReturnPressed: if (root.enabled) root.clicked()
    Keys.onEnterPressed: if (root.enabled) root.clicked()
    GlassIcon { anchors.centerIn: parent; name: root.icon
                weight: root.selected ? "fill" : "bold"
                width: Theme.iconGlyph; height: Theme.iconGlyph
                color: !root.enabled ? Theme.disabledText
                     : root.selected ? Theme.accentText : Theme.text }
    MouseArea { id: area; anchors.fill: parent
                hoverEnabled: root.enabled // no hover delivery while disabled
                enabled: root.enabled
                onClicked: { root.forceActiveFocus(); root.clicked() } }
    Accessible.role: Accessible.Button; Accessible.name: root.label
    Accessible.onPressAction: if (root.enabled) root.clicked()
}
