import QtQuick
// Tahoe unified toolbar: NO slab. Content scrolls under; controls sit
// in floating glass capsules (GlassGroup). Only a scroll-edge fade.
Item {
    Rectangle { anchors.top: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 18; z: 50
        gradient: Gradient { GradientStop { position: 0; color: Theme.windowShade }
                             GradientStop { position: 1; color: "transparent" } } }
}
