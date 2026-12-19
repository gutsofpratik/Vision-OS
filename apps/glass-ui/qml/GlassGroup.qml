import QtQuick
// Floating glass capsule grouping related toolbar controls.
Rectangle {
    id: root
    default property alias content: row.children
    property int pad: 4
    implicitWidth: row.implicitWidth + pad * 2
    implicitHeight: Theme.groupH
    radius: height / 2
    color: Theme.capsule
    border.color: Theme.hairline; border.width: 1
    Loader { // specular strip, destroyed under Reduce Transparency
        anchors.fill: parent
        active: !Theme.reduceTransparency
        sourceComponent: Rectangle { anchors.top: parent.top; anchors.topMargin: 1
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: Theme.specularInset; anchors.rightMargin: Theme.specularInset
        height: 1; color: Theme.specular; opacity: 0.65 }
    }
    Row { id: row; anchors.centerIn: parent; spacing: Theme.space2 }
}
