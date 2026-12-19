import QtQuick
// Floating glass capsule grouping related toolbar controls.
Rectangle {
    id: root
    default property alias content: row.children
    property int pad: 4
    readonly property int _pad2: pad * 2
    implicitWidth: row.implicitWidth + _pad2
    implicitHeight: Theme.groupH
    radius: height / 2
    color: Theme.capsule
    border.color: Theme.hairline; border.width: 1
    // Specular strip: direct rect, invisible under Reduce
    // Transparency (Loader+rect was two objects for one strip).
    Rectangle { visible: Theme.edgesOn
        x: Theme.specularInset; y: 1
        width: parent.width - Theme.specularInset * 2
        height: 1; color: Theme.specular; opacity: 0.65 }
    Row { id: row; anchors.centerIn: parent; spacing: Theme.space2 }
}
