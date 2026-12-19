import QtQuick
// System-Settings-style grouped inset list: quiet header + glass card.
Column {
    id: root
    property string title: ""
    readonly property bool _hasTitle: root.title.length > 0
    default property alias rows: cardColumn.children
    width: parent ? parent.width : 520; spacing: Theme.sectionHeaderGap
    // Direct Text (visible toggles): a Loader+Text pair per section
    // for a title that is almost always present was pure overhead.
    Text { visible: root._hasTitle
           x: Theme.rowInset; width: Math.max(0, root.width - Theme.rowInset)
           text: root._hasTitle ? root.title : ""; color: Theme.muted
           elide: Text.ElideRight
           font.family: Theme.font; font.pixelSize: Theme.subhead; font.weight: Font.DemiBold }
    // 1px border at separator strength: card boundary must not be
    // weaker than the hairlines inside it (white-on-white before).
    GlassPanel { width: root.width; radius: Theme.radiusCard; color: Theme.grouped
                 border.width: 1; border.color: Theme.separator
                 edgeOverlays: false
                 implicitHeight: cardColumn.implicitHeight
        Column { id: cardColumn; width: root.width } }
}
