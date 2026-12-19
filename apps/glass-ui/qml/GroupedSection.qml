import QtQuick
// System-Settings-style grouped inset list: quiet header + glass card.
Column {
    id: root
    property string title: ""
    readonly property bool _hasTitle: root.title.length > 0
    default property alias rows: cardColumn.children
    width: parent && isFinite(parent.width)
           ? Math.max(0, parent.width) : 520
    // Explicit caller width:NaN still poisoned the card;
    // _w is the finite measure every part below uses.
    readonly property real _w: isFinite(root.width)
        ? Math.max(0, root.width) : 520
    spacing: Theme.sectionHeaderGap
    // Direct Text (visible toggles): a Loader+Text pair per section
    // for a title that is almost always present was pure overhead.
    Text { visible: root._hasTitle
           x: Theme.rowInset
           width: Math.max(0, root._w - Theme.rowInset)
           Accessible.role: Accessible.Heading
           Accessible.name: root.title
           text: root._hasTitle ? root.title : ""; color: Theme.muted
           elide: Text.ElideRight
           font.family: Theme.font; font.pixelSize: Theme.subhead; font.weight: Font.DemiBold }
    GlassPanel { width: root._w; radius: Theme.radiusCard; color: Theme.grouped; border.width: 0
                 edgeOverlays: false
                 implicitHeight: cardColumn.implicitHeight
        Column { id: cardColumn; width: root._w } }
}
