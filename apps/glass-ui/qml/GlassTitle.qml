import QtQuick
// Large quiet content title + optional subtitle (mac hierarchy).
// Both lines elide to the component's width instead of overflowing
// or clipping mid-glyph: give GlassTitle a width (or anchors) and a
// long title truncates with an ellipsis. With no width set, the
// Column sizes to the longer line's natural width as before — the
// `root.width > 0` guard is what keeps that case working (binding
// Text.width straight to root.width makes the Column's implicit
// width collapse to 0, verified on Qt 6.4).
// (Callers no longer need the `clip: true` workaround.)
Column {
    id: root
    property string title: ""
    property string subtitle: ""
    property int size: Theme.title1
    // Finite size: size:0/negative/NaN broke the title's font
    // metrics (invisible title, layout warnings per frame).
    readonly property int _size: isFinite(root.size)
        ? Math.max(8, Math.min(64, root.size)) : Theme.title1
    spacing: 2
    readonly property real _textWidth: root.width > 0 ? root.width : -1
    readonly property bool _hasSubtitle: root.subtitle.length > 0
    readonly property bool _hasTitle: root.title.length > 0
    Text { visible: root._hasTitle
           width: root._textWidth > 0 ? root._textWidth : implicitWidth
           elide: Text.ElideRight
           // Hidden title carries no text (subtitle precedent).
           text: root._hasTitle ? root.title : ""
           color: Theme.text; font.family: Theme.font
           Accessible.role: Accessible.Heading
           Accessible.name: root.title
           font.pixelSize: root._size; font.weight: Font.DemiBold }
    Text { visible: root._hasSubtitle
           width: root._textWidth > 0 ? root._textWidth : implicitWidth
           elide: Text.ElideRight
           // Hidden subtitle carries no text (no layout work).
           text: root._hasSubtitle ? root.subtitle : ""
           color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.callout }
}
