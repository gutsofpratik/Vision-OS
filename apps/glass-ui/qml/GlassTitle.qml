import QtQuick
// Large quiet content title + optional subtitle (mac hierarchy).
Column {
    property string title: ""
    property string subtitle: ""
    property int size: Theme.title1
    spacing: 2
    Text { text: parent.title; color: Theme.text; font.family: Theme.font
           font.pixelSize: parent.size; font.weight: Font.DemiBold }
    Text { visible: parent.subtitle.length > 0; text: parent.subtitle
           color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.callout }
}
