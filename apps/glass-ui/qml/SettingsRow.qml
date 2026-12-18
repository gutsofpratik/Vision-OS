import QtQuick
// One grouped-list row: label + optional detail left, control right,
// hairline separator (suppressed on the last row via `last`).
Item {
    id: root
    property string label: ""; property string detail: ""; property bool last: false
    default property alias control: controlSlot.children
    width: parent ? parent.width : 520
    implicitHeight: root.detail.length > 0 ? Theme.rowHeightDetail : Theme.rowHeight
    Column { anchors.left: parent.left; anchors.leftMargin: Theme.rowInset
             anchors.right: controlSlot.left; anchors.rightMargin: Theme.space12
             anchors.verticalCenter: parent.verticalCenter; spacing: 1
        Text { text: root.label; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fontSize; elide: Text.ElideRight; width: parent.width }
        Text { visible: root.detail.length > 0; text: root.detail; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.subhead; elide: Text.ElideRight; width: parent.width } }
    Row { id: controlSlot; anchors.right: parent.right; anchors.rightMargin: Theme.rowInset
          anchors.verticalCenter: parent.verticalCenter; spacing: 8 }
    Rectangle { visible: !root.last; anchors.bottom: parent.bottom; anchors.left: parent.left
                anchors.leftMargin: Theme.rowInset; anchors.right: parent.right
                height: Theme.hairlineWidth; color: Theme.separator }
}
