pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
// Glass popover: anchored translucent panel with a small arrow pointing
// at its anchor, hairline, soft shadow, fade+scale from the anchor edge.
// Click-away or Esc dismisses. Content goes in the default slot:
//   GlassPopover { id: pop; panelWidth: 280; panelHeight: 180; Column { ... } }
//   pop.openAt(anchorItem)  // centres under the anchor, flips above
//                           // when there is no room below, clamps in-window
// Motion: `shown` drives fade+scale (fadeMs OutCubic); `visible`
// outlives the exit fade so closing animates, interruptible both ways.
// Original component, no Apple/Microsoft assets.
Item {
    id: root
    default property alias content: contentHolder.data
    property int panelWidth: 300
    property int panelHeight: 200
    property bool arrowAbove: true // arrow on top edge (panel below anchor)
    readonly property color panelColor: Theme.panelColor
    readonly property bool shown: _shown
    property bool _shown: false
    signal dismissed()
    visible: root._shown || panel.opacity > 0.01
    anchors.fill: parent
    z: 19000

    function openAt(anchor) {
        // Opened from Component.onCompleted, neither root nor anchor
        // is laid out yet (all zeros -> panel pinned top-left).
        if (root.width === 0 || anchor.width === 0) {
            // No Timer object per popover for this rare path: retry
            // next frame, bounded so a never-laid-out anchor cannot
            // spin callLater forever.
            if (root._deferTries < 10) {
                root._deferTries++
                Qt.callLater(function() { root.openAt(anchor) })
            }
            return
        }
        root._deferTries = 0
        const p = anchor.mapToItem(root, 0, 0)
        const cx = p.x + anchor.width / 2
        root.arrowAbove = (p.y + anchor.height + panel.height + 16 <= root.height)
        panel.x = Math.max(6, Math.min(cx - panel.width / 2,
                                       root.width - panel.width - 6))
        panel.y = root.arrowAbove ? p.y + anchor.height + 10
                                  : Math.max(6, p.y - panel.height - 10)
        arrow.x = Math.max(panel.x + 14,
                           Math.min(cx - 7, panel.x + panel.width - 28))
        arrow.y = root.arrowAbove ? panel.y - 6 : panel.y + panel.height - 8
        root._shown = true
        root.forceActiveFocus()
    }
    function close() {
        if (root._shown) { root._shown = false; root.dismissed() }
    }

    property int _deferTries: 0
    focus: root._shown
    Keys.onEscapePressed: root.close()
    // Click-away catcher exists only while shown (every popover
    // used to carry a full-window MouseArea from startup).
    Loader { anchors.fill: parent; active: root._shown
             sourceComponent: MouseArea { anchors.fill: parent
                                          onClicked: root.close() } }

    Loader { // shadow, built only while the popover is on screen
        anchors.fill: parent
        active: root.visible
        sourceComponent: Rectangle { x: panel.x; y: panel.y + 5; width: panel.width
                height: panel.height; radius: Theme.radiusPopover
                color: Theme.shadowSoft; opacity: panel.opacity }
    }
    Rectangle {
        id: panel
        width: Math.min(root.panelWidth, Math.max(160, root.width - 12))
        height: Math.min(root.panelHeight, Math.max(120, root.height - 12))
        radius: Theme.radiusPopover
        color: root.panelColor
        border.color: Theme.hairline; border.width: 1
        opacity: root._shown ? 1 : 0
        scale: root._shown || Theme.reduceMotion ? 1 : Theme.popoverScaleFrom
        transformOrigin: root.arrowAbove ? Item.Top : Item.Bottom
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                    : root._shown ? Theme.popoverInMs : Theme.popoverOutMs
            easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0
                    : root._shown ? Theme.popoverInMs : Theme.popoverOutMs
            easing.type: Easing.OutCubic } }
        Item { id: contentHolder; anchors.fill: parent; anchors.margins: 14 }
        Loader { anchors.fill: parent; z: -1; active: root._shown
                 sourceComponent: MouseArea { anchors.fill: parent
                                              onClicked: {} } } // swallow
    }
    // Arrow: rotated square sharing the panel material; the half inside
    // the panel is hidden by drawing order (panel border line crosses it,
    // which reads as the hairline continuing around the arrow).
    Loader { // arrow, built only while the popover is on screen
        id: arrow
        width: 14; height: 14
        active: root.visible
        sourceComponent: Rectangle {
            anchors.fill: parent
            rotation: 45; radius: 2
            color: root.panelColor
            border.color: Theme.hairline; border.width: 1
            opacity: panel.opacity
        }
        z: -1
    }
}
