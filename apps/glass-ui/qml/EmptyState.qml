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
    Rectangle { x: Math.max(0, (root.width - 64) / 2)
        width: 64; height: 64; radius: 32; color: Theme.grouped
// Direct parts, visible-toggled: two Loaders for one icon OR
        // one glyph was pure object overhead in every empty state.
        // Name gated too: a hidden GlassIcon still resolved and
        // decoded its SVG on every glyph-mode empty state.
        GlassIcon { visible: !root._hasGlyph
            x: 18; y: 18 // (64-28)/2, fixed disc + glyph
            name: root._hasGlyph ? "" : (root._hasIcon ? root.icon : "info")
            weight: "regular"
            width: 28; height: 28; color: Theme.muted }
        Text { visible: root._hasGlyph
            x: (parent.width - width) / 2
            y: (parent.height - height) / 2
            text: root._hasGlyph ? root.glyph : ""; color: Theme.muted; font.pixelSize: Theme.largeTitle } }
    Text { visible: root._hasTitle
           width: Math.max(0, root.width); elide: Text.ElideRight
           horizontalAlignment: Text.AlignHCenter
           text: root._hasTitle ? root.title : ""
           Accessible.role: Accessible.Heading
           Accessible.name: root.title
           color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.title3
           font.weight: Font.DemiBold }
    Text { visible: root._hasDetail
           width: Math.max(0, root.width)
           text: root._hasDetail ? root.detail : ""
           color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.callout
           wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter }
}
