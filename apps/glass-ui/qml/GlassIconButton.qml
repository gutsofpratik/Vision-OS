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
    opacity: enabled ? 1 : 0.35
    scale: area.pressed && root.enabled && !Theme.reduceMotion ? Theme.pressScale : 1
    color: selected ? Theme.selection : (area.containsMouse ? Theme.hover : "transparent")
    border.color: root.activeFocus ? Theme.accent : "transparent"
    border.width: root.activeFocus ? 2 : 0
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    activeFocusOnTab: root.enabled
    Keys.onSpacePressed: if (root.enabled) root.clicked()
    Keys.onReturnPressed: if (root.enabled) root.clicked()
    GlassIcon { anchors.centerIn: parent; name: root.icon
                width: Theme.iconGlyph; height: Theme.iconGlyph
                color: root.selected ? Theme.accent : Theme.text }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                enabled: root.enabled
                onClicked: { root.forceActiveFocus(); root.clicked() } }
    Accessible.role: Accessible.Button; Accessible.name: root.label
    Accessible.onPressAction: if (root.enabled) root.clicked()
}
