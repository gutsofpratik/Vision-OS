import QtQuick
Column {
    id: root
    property string glyph: ""; property string icon: ""
    property string title: ""; property string detail: ""
    spacing: 8; width: 340
    Rectangle { anchors.horizontalCenter: parent.horizontalCenter
        width: 64; height: 64; radius: 32; color: Theme.grouped
Loader { active: root.glyph.length === 0; anchors.centerIn: parent
            sourceComponent: GlassIcon {
            name: root.icon.length > 0 ? root.icon : "info"; weight: "regular"
            width: 28; height: 28; color: Theme.muted } }
        Loader { active: root.glyph.length > 0; anchors.centerIn: parent
            sourceComponent: Text {
            text: root.glyph; color: Theme.muted; font.pixelSize: Theme.largeTitle } } }
    Loader { active: root.title.length > 0; visible: active
           width: parent.width
           sourceComponent: Text { width: parent.width; elide: Text.ElideRight
           horizontalAlignment: Text.AlignHCenter; text: root.title
           color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.title3
           font.weight: Font.DemiBold } }
    Loader { active: root.detail.length > 0
           visible: active
           anchors.horizontalCenter: parent.horizontalCenter
           width: parent.width
           sourceComponent: Text { text: root.detail
           color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.callout
           wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; width: parent.width } }
}
