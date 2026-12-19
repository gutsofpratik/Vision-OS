import QtQuick
// Floating glass capsule grouping related toolbar controls.
Rectangle {
    id: root
    default property alias content: row.children
    property int pad: 4
    // Finite pad: pad:NaN poisoned implicitWidth for the group.
    readonly property int _pad: isFinite(root.pad)
        ? Math.max(0, root.pad) : 4
    readonly property int _pad2: root._pad * 2
    readonly property real _specW: isFinite(root.width)
        ? Math.max(0, root.width - Theme.specularInset * 2) : 0
    implicitWidth: row.implicitWidth + _pad2
    // Grow for taller content: fixed groupH overflowed a
    // 40px control above/below the capsule.
    implicitHeight: Math.max(Theme.groupH,
                             row.implicitHeight + _pad2)
    radius: isFinite(height) ? Math.max(0, height) / 2 : 0
    color: Theme.capsule
    border.color: Theme.hairline; border.width: 1
    // Specular strip: direct rect, invisible under Reduce
    // Transparency (Loader+rect was two objects for one strip).
    Rectangle { visible: Theme.edgesOn
        x: Theme.specularInset; y: 1
        width: root._specW
        height: 1; color: Theme.specular; opacity: 0.65 }
    // Wider-than-group content pins to the pad instead of
    // overflowing both ends (first control stays reachable).
    Row { id: row; x: Math.max(root._pad, (root.width - width) / 2)
          y: Math.max(0, (root.height - height) / 2)
          spacing: Theme.space2 }
}
