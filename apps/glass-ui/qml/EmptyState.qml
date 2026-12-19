import QtQuick
Column {
    id: root
    property string glyph: ""; property string icon: ""
    property string title: ""; property string detail: ""
    readonly property bool _hasGlyph: root.glyph.length > 0
    readonly property bool _hasIcon: root.icon.length > 0
    readonly property bool _hasTitle: root.title.length > 0
    readonly property bool _hasDetail: root.detail.length > 0
    spacing: 8; width: 340
    // Finite width: a caller width:NaN poisoned every centred
    // part below (Math.max(0, NaN) is NaN).
    readonly property real _w: isFinite(root.width)
        ? Math.max(0, root.width) : 340
    Rectangle { x: Math.max(0, (root._w - 64) / 2)
        width: Math.min(64, root._w); height: 64
        radius: Math.min(32, width / 2) // narrow: ellipse disc
        color: Theme.grouped
        Accessible.ignored: true // decorative disc/glyph
// Direct parts, visible-toggled: two Loaders for one icon OR
        // one glyph was pure object overhead in every empty state.
        // Name gated too: a hidden GlassIcon still resolved and
        // decoded its SVG on every glyph-mode empty state.
        GlassIcon { visible: !root._hasGlyph
            x: (parent.width - 28) / 2; y: 18 // centred in disc
            name: root._hasGlyph ? "" : (root._hasIcon ? root.icon : "info")
            weight: "regular"
            width: 28; height: 28; color: Theme.muted }
        Text { visible: root._hasGlyph
            x: (parent.width - width) / 2
            y: (parent.height - height) / 2
            text: root._hasGlyph ? root.glyph : ""; color: Theme.muted
            font.family: Theme.font; font.pixelSize: Theme.largeTitle } }
    Text { visible: root._hasTitle
           width: root._w; elide: Text.ElideRight
           horizontalAlignment: Text.AlignHCenter
           text: root._hasTitle ? root.title : ""
           Accessible.role: Accessible.Heading
           Accessible.name: root.title
           color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.title3
           font.weight: Font.DemiBold }
    Text { visible: root._hasDetail
           width: root._w
           text: root._hasDetail ? root.detail : ""
           color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.callout
           wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter }
}
