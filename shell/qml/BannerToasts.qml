pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassShell
// Banner toasts, top-right under the menu bar. Critically damped
// spring entry (no bounce, interruptible), auto-expire per sender, click
// opens the centre. Focus mode suppresses non-critical banners in the
// C++ store, so anything here is allowed to show. Hidden while locked.
Window {
    id: win
    objectName: "banners"
    visible: Notifications.banners.length > 0 && !ShellState.locked
    color: "transparent"; flags: Qt.FramelessWindowHint
    width: 384; height: toastCol.implicitHeight + 52
    Column { id: toastCol; anchors.top: parent.top; anchors.topMargin: 40
             anchors.right: parent.right; anchors.rightMargin: 12
             width: 360; spacing: 8
        Repeater { model: Notifications.banners
            Item { id: slot; required property var modelData
                width: toastCol.width; height: card.implicitHeight
                NotificationCard { id: card; width: slot.width; item: slot.modelData
                    bannerMode: true
                    property bool entered: false
                    x: entered ? 0 : 56
                    opacity: entered ? 1 : 0
                    scale: entered ? 1 : 0.96
                    transformOrigin: Item.Right
                    Behavior on x { SpringAnimation { spring: Theme.springPanel
                        damping: Theme.springDamping; epsilon: 0.1 } }
                    Behavior on scale { SpringAnimation {
                        spring: Theme.springPanel
                        damping: Theme.springDamping; epsilon: 0.002 } }
                    Behavior on opacity { NumberAnimation { duration: 200
                        easing.type: Easing.OutQuint } }
                    Component.onCompleted: card.entered = true
                    onCardClicked: {
                        Notifications.dismissBanner(slot.modelData.id)
                        ShellState.notificationsOpen = true
                    }
                    onActionClicked: key =>
                        Notifications.invokeAction(slot.modelData.id, key)
                    onCloseClicked: Notifications.dismissBanner(slot.modelData.id) }
            } }
    }
}
