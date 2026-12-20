pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
// Shared popup (pull-down) button: grey pill, label left,
// up/down double-chevron right, checkmark menu at least as wide
// as the field (video Settings popup grammar). Replaces the four
// copy-pasted `pk` components in the Settings panes (24 C17) --
// panes migrate by swapping the type, API mirrors the old shape:
//   GlassPopupButton { label: "Automatic"; items: ["Automatic","Never"]
//                      currentIndex: 0; onPicked: i => ... }
// items entries are strings or {label, enabled?, id?} objects.
Rectangle {
    id: root
    property string label: ""
    property var items: []
    property int currentIndex: -1
    // enabled is Item.enabled: ancestor disable propagates.
    signal picked(int index)
    readonly property bool _focused: root.activeFocus && root.enabled
                                     && Theme.keyboardNavigation
    implicitWidth: Math.max(120, text.implicitWidth + 44)
    implicitHeight: Theme.fieldH
    radius: Theme.radiusField
    color: !root.enabled ? Theme.disabledCapsule
         : area.pressed ? Theme.sidebarSelectionHover
         : area.containsMouse ? Theme.capsuleHover : Theme.capsule
    border.color: root._focused ? Theme.appAccent : Theme.hairline
    border.width: root._focused ? 2 : 1
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    activeFocusOnTab: root.enabled
    onActiveFocusChanged: if (root.activeFocus) Theme.noteFocusArrival()
    function openMenu() {
        if (!root.enabled || root.items.length === 0)
            return
        const model = []
        for (let i = 0; i < root.items.length; ++i) {
            const e = root.items[i]
            model.push(typeof e === "string"
                ? { label: e, checked: i === root.currentIndex }
                : { label: String(e.label),
                    checked: i === root.currentIndex,
                    enabled: e.enabled !== false,
                    id: e.id !== undefined ? String(e.id) : String(e.label) })
        }
        // The menu surface is window-sized; reparent it out of
        // this button into the window content item once, or its
        // clamp math sees a button-sized root.
        if (Window.window && menu.parent !== Window.window.contentItem)
            menu.parent = Window.window.contentItem
        menu.model = model
        menu.minWidth = root.width
        menu.currentIndex = root.currentIndex
        const p = root.mapToItem(null, 0, root.height + 4)
        menu.openAt(p.x, p.y)
    }
    Keys.onPressed: event => {
        Theme.noteKeyboard()
        if (!root.enabled)
            return
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter || event.key === Qt.Key_Down) {
            root.openMenu()
            event.accepted = true
        }
    }
    Text {
        id: text
        anchors.left: parent.left
        anchors.leftMargin: Theme.space10
        anchors.right: chevrons.left
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        elide: Text.ElideRight
        text: root.label
        color: root.enabled ? Theme.text : Theme.disabledText
        font.family: Theme.font
        font.pixelSize: Theme.fontSize
    }
    // Double-chevron glyph column (up/down), drawn from two carets.
    Item {
        id: chevrons
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        width: 12; height: 16
        GlassIcon {
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            name: "chevron-up"; width: 11; height: 11
            color: root.enabled ? Theme.muted : Theme.disabledText
        }
        GlassIcon {
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            name: "chevron-down"; width: 11; height: 11
            color: root.enabled ? Theme.muted : Theme.disabledText
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        preventStealing: true
        hoverEnabled: root.enabled
        enabled: root.enabled
        cursorShape: Qt.ArrowCursor
        onClicked: {
            Theme.noteMouseFocus()
            root.forceActiveFocus()
            root.openMenu()
        }
    }
    GlassContextMenu {
        id: menu
        onTriggered: index => {
            root.currentIndex = index
            root.picked(index)
            root.forceActiveFocus()
        }
        onDismissed: root.forceActiveFocus()
    }
    Accessible.role: Accessible.Button
    Accessible.name: root.label
    Accessible.onPressAction: root.openMenu()
}
