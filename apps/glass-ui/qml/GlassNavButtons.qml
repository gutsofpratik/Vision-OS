import QtQuick
// THE back/forward pair (Pratik Dec 23: "what the fuck is this
// back button"). Frame grammar f-0232/f-1486: ONE white glass
// capsule, two thin stroke chevrons, no divider, title ~12px
// after the capsule on the same centre line. Disabled chevron
// goes pale (Theme.disabledGlyph), capsule unchanged, no hover,
// no tooltip. Single-back sites set showForward: false and get
// the same capsule with one chevron - never a text "‹ Back".
// Usage: GlassNavButtons { canBack: model.canGoBack
//                          canForward: model.canGoForward
//                          onBack: model.goBack()
//                          onForward: model.goForward() }
GlassGroup {
    id: root
    property bool canBack: true
    property bool canForward: false
    property bool showForward: true
    property string backLabel: qsTr("Back")
    property string forwardLabel: qsTr("Forward")
    signal back()
    signal forward()
    pad: 2
    GlassIconButton {
        icon: "chevron-left"; label: root.backLabel
        implicitWidth: 30; implicitHeight: 28
        enabled: root.canBack
        onClicked: root.back()
    }
    GlassIconButton {
        visible: root.showForward
        icon: "chevron-right"; label: root.forwardLabel
        implicitWidth: 30; implicitHeight: 28
        enabled: root.canForward
        onClicked: root.forward()
    }
}
