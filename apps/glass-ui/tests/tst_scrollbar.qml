// GlassScrollBar regression: Settings panes scroll by setting
// contentY directly (interactive:false + WheelHandler), which
// never sets Flickable.moving -- the thumb must still appear on
// contentY change, stay hoverable while scrollable, and drag.
import QtQuick
import QtQuick.Window
import QtTest
import GlassUI
TestCase {
    name: "GlassScrollBar"; when: windowShown
    Window { id: win; width: 420; height: 340; visible: true
        Flickable { id: flick; anchors.fill: parent; clip: true
            interactive: false
            contentHeight: col.implicitHeight + 48
            WheelHandler { target: null
                onWheel: function(ev) {
                    var maxY = Math.max(0, flick.contentHeight - flick.height)
                    var d = ev.angleDelta.y !== 0 ? ev.angleDelta.y / 2
                                                  : ev.pixelDelta.y
                    flick.contentY = Math.max(0, Math.min(maxY, flick.contentY - d))
                    ev.accepted = true } }
            Column { id: col; anchors.left: parent.left
                     anchors.right: parent.right; y: 10
                Repeater { model: 30
                    delegate: Rectangle { width: col.width; height: 60
                        color: "#333"
                        MouseArea { anchors.fill: parent
                                    preventStealing: true } } } }
        }
        GlassScrollBar { id: bar; target: flick; mode: "automatic"
            anchors.right: parent.right; anchors.top: parent.top
            anchors.bottom: parent.bottom; z: 6 }
    }
    function test_wheel_shows_bar_and_drag_scrolls() {
        wait(300)
        verify(bar.scrollable, "scrollable")
        verify(bar.visible, "hit area alive while scrollable")
        mouseWheel(flick, 200, 150, 0, -120)
        compare(flick.contentY, 60)
        wait(400)
        verify(bar.opacity > 0.5, "thumb shown after wheel contentY change")
        // Drag thumb down: press near top of track, move down.
        var before = flick.contentY
        mousePress(bar, 6, 20)
        mouseMove(bar, 6, 160)
        mouseRelease(bar, 6, 160)
        verify(flick.contentY > before, "scrollbar drag scrolls")
    }
}
