import QtQuick
// Tahoe unified toolbar: NO slab. Content scrolls under; controls sit
// in floating glass capsules (GlassGroup). Only a scroll-edge fade.
Item {
    id: root
    Accessible.ignored: true // scroll-edge fade is decorative
    // x/y/width, not three anchors re-evaluated per toolbar resize.
    // Finite parent height too: height:NaN put the fade at y:NaN.
    Rectangle { y: parent && isFinite(parent.height)
                   ? Math.max(0, parent.height) : 0
                width: parent && isFinite(parent.width)
                       ? Math.max(0, parent.width) : 0
                height: 18; z: 50
                visible: width > 0
        gradient: Gradient { GradientStop { position: 0; color: Theme.windowShade }
                             GradientStop { position: 1; color: "transparent" } } }
}
