import QtQuick
// System-Settings-style grouped inset list: quiet header + glass card.
Column {
    id: root
    property string title: ""
    default property alias rows: cardColumn.children
    width: parent ? parent.width : 520; spacing: Theme.sectionHeaderGap
    Text { visible: root.title.length > 0; text: root.title; color: Theme.muted
           x: Theme.rowInset; width: Math.max(0, root.width - Theme.rowInset)
           elide: Text.ElideRight
           font.family: Theme.font; font.pixelSize: Theme.subhead; font.weight: Font.DemiBold }
    GlassPanel { width: parent.width; radius: Theme.radiusCard; color: Theme.grouped; border.width: 0
                 implicitHeight: cardColumn.implicitHeight
        Column { id: cardColumn; width: parent.width } }
}
