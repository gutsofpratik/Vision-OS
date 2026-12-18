pragma ComponentBehavior: Bound
import QtQuick
import GlassShell
// One notification, shared by the centre list and banner toasts.
// Original glass card: translucent fill, hairline border, blue primary.
Rectangle {
    id: root
    property var item: ({})
    property bool bannerMode: false
    signal cardClicked()
    signal actionClicked(string key)
    signal dismissClicked()
    signal snoozeClicked()
    signal closeClicked()
    property int staggerIndex: -1
    property real entered: staggerIndex >= 0 ? 0 : 1
    opacity: entered
    transform: [ Translate { y: (1 - root.entered) * 10 },
                 Translate { y: cardHover.hovered && !root.bannerMode
                                ? -1 : 0
                     Behavior on y { enabled: !Theme.reduceMotion
                         SpringAnimation { spring: Theme.springSnap
                         damping: Theme.springDamping; epsilon: 0.05 } } } ]
    SequentialAnimation {
        PauseAnimation { duration: root.staggerIndex >= 0
                                   && !Theme.reduceMotion
                                   ? Math.min(root.staggerIndex, 8) * 40 : 0 }
        NumberAnimation { target: root; property: "entered"
            from: root.staggerIndex >= 0 ? 0 : 1; to: 1
            duration: Theme.reduceMotion ? 0 : 360
            easing.type: Easing.OutQuint }
        running: root.staggerIndex >= 0 }
    HoverHandler { id: cardHover }
    radius: 16
    // Banners float over arbitrary wallpaper: own glass backing.
    color: Theme.glassStrong
    border.color: Theme.hairline; border.width: 1
    implicitHeight: content.implicitHeight + 24
    MouseArea { anchors.fill: parent; onClicked: root.cardClicked() }
    Row { id: content; anchors.left: parent.left; anchors.right: parent.right
          anchors.top: parent.top; anchors.margins: 12; spacing: 10
        Rectangle { width: 36; height: 36; radius: 10; color: Theme.off
            Image { id: iconImg; anchors.centerIn: parent; width: 28; height: 28
                    source: root.item.icon && root.item.icon.charAt(0) === "/"
                            ? "file://" + root.item.icon : ""
                    sourceSize.width: 56; sourceSize.height: 56
                    visible: status === Image.Ready }
            SystemIcon { anchors.centerIn: parent; name: "bell"
                   width: 18; height: 18; color: Theme.text
                   visible: !root.item.icon || root.item.icon.charAt(0) !== "/"
                           || iconImg.status === Image.Error } }
        Column { width: content.width - 46; spacing: 2
            Row { width: parent.width; spacing: 6
                Text { text: root.item.app || ""; color: Theme.muted; elide: Text.ElideRight
                       width: parent.width - timeText.implicitWidth - 19
                       font.family: Theme.font; font.pixelSize: Theme.subhead; font.bold: true }
                Rectangle { width: 7; height: 7; radius: 3.5
                            anchors.verticalCenter: parent.verticalCenter
                            visible: root.item.urgency !== 1
                            color: root.item.urgency >= 2 ? "#ff453a" : Theme.muted }
                // Differentiate without colour: urgency is words,
                // not only a red/grey dot.
                Text { visible: Theme.differentiateWithoutColour
                                && root.item.urgency !== 1
                       anchors.verticalCenter: parent.verticalCenter
                       text: root.item.urgency >= 2 ? "Critical" : "Low"
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.caption; font.bold: true }
                Text { id: timeText; text: root.item.time || ""; color: Theme.muted
                       font.family: Theme.font; font.pixelSize: Theme.subhead } }
            Text { text: root.item.summary || ""; color: Theme.text; width: parent.width
                   wrapMode: Text.Wrap; maximumLineCount: 2
                   elide: Text.ElideRight
                   font.family: Theme.font
                   font.pixelSize: Theme.fontSize; font.bold: true }
            Text { text: root.item.body || ""; color: Theme.muted; width: parent.width
                   wrapMode: Text.Wrap; visible: text !== ""
                   maximumLineCount: root.bannerMode ? 3 : 6
                   elide: Text.ElideRight
                   font.family: Theme.font; font.pixelSize: Theme.callout }
            Flow { width: parent.width; spacing: 6; topPadding: 4
                Repeater { model: root.item.actions || []
                    PillButton { required property var modelData
                        label: modelData.label
                        visible: modelData.key !== "default"
                        onClicked: root.actionClicked(modelData.key) } }
                PillButton { label: "Snooze 15m"; visible: !root.bannerMode
                             onClicked: root.snoozeClicked() }
                PillButton { label: root.bannerMode ? "Close" : "Dismiss"
                             onClicked: root.bannerMode ? root.closeClicked()
                                                         : root.dismissClicked() } }
        }
    }
}
