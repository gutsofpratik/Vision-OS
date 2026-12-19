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
    Rectangle { anchors.horizontalCenter: parent.horizontalCenter
        width: 64; height: 64; radius: 32; color: Theme.grouped
// Direct parts, visible-toggled: two Loaders for one icon OR
        // one glyph was pure object overhead in every empty state.
        GlassIcon { visible: !root._hasGlyph
            anchors.centerIn: parent
            name: root._hasIcon ? root.icon : "info"; weight: "regular"
            width: 28; height: 28; color: Theme.muted }
        Text { visible: root._hasGlyph; anchors.centerIn: parent
            text: root.glyph; color: Theme.muted; font.pixelSize: Theme.largeTitle } }
    Text { visible: root._hasTitle
           width: parent.width; elide: Text.ElideRight
           horizontalAlignment: Text.AlignHCenter; text: root.title
           color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.title3
           font.weight: Font.DemiBold }
    Text { visible: root._hasDetail
           anchors.horizontalCenter: parent.horizontalCenter
           width: parent.width; text: root.detail
           color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.callout
           wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter }
}
