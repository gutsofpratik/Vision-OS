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
    // Bare glyph, no icon-in-circle disc (video empty states are
    // glyph + one line; the disc read as a button that does nothing).
    Rectangle { anchors.horizontalCenter: parent.horizontalCenter
        width: 64; height: 48; radius: 0; color: "transparent"
// Direct parts, visible-toggled: two Loaders for one icon OR
        // one glyph was pure object overhead in every empty state.
        // Name gated too: a hidden GlassIcon still resolved and
        // decoded its SVG on every glyph-mode empty state.
        GlassIcon { visible: !root._hasGlyph
            anchors.centerIn: parent
            name: root._hasGlyph ? "" : (root._hasIcon ? root.icon : "info")
            weight: "regular"
            width: 36; height: 36; color: Theme.muted }
        Text { visible: root._hasGlyph; anchors.centerIn: parent
            textFormat: Text.PlainText
            text: root._hasGlyph ? root.glyph : ""; color: Theme.muted
            font.family: Theme.font; font.pixelSize: Theme.largeTitle } }
    Text { visible: root._hasTitle
           textFormat: Text.PlainText
           width: root.width; elide: Text.ElideRight
           horizontalAlignment: Text.AlignHCenter
           text: root._hasTitle ? root.title : ""
           color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.title3
           font.weight: Font.DemiBold }
    Text { visible: root._hasDetail
           textFormat: Text.PlainText
           width: root.width; text: root._hasDetail ? root.detail : ""
           color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.callout
           wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter }
}
