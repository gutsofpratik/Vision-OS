import QtQuick
// MacShell contourglow (MIT): cursor-nearest outline light for
// Spotlight/hover surfaces. amount fades with hover.
Item {
    id: root
    property point mouse: Qt.point(width / 2, height / 2)
    property real amount: 0
    property real cornerR: 16
    property color tint: "white"
    Behavior on amount { NumberAnimation { duration: Theme.hoverMs } }
    ShaderEffect {
        x: -12; y: -12; width: root.width + 24; height: root.height + 24
        visible: root.amount > 0.01 && !Theme.solidGlass
        fragmentShader: "qrc:/glass-ui/shaders/contourglow.frag.qsb"
        property vector2d itemSize: Qt.vector2d(width, height)
        property vector2d mouse: Qt.vector2d(root.mouse.x, root.mouse.y)
        property real pad: 12
        property real cornerR: root.cornerR
        property real amount: root.amount
        property real spread: 140
        property vector4d tint: Qt.vector4d(root.tint.r, root.tint.g, root.tint.b, 1)
    }
}
