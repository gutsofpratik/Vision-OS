// batch1102 runtime: Testing1099 F1-F8 behaviour, harness not VM.
import QtQuick
import QtQuick.Window
import QtTest
import GlassUI
TestCase {
    name: "TrafficLights1102"; when: windowShown
    Window { id: win; width: 420; height: 200; visible: true
        property int under: 0
        MouseArea { anchors.fill: parent
                    onClicked: win.under++ }
        TrafficLights { id: tl; x: 14; y: 14
            autoWindowActions: false
            property int closes: 0; property int zooms: 0
            onCloseClicked: closes++
            onZoomClicked: zooms++ }
        Item { id: pane; x: 14; y: 80; width: 0; height: 40; clip: true
            TrafficLights { id: hiddenTl; x: 0; y: 0 } }
    }
    function disc(name) {
        function walk(item) {
            if (!item) return null
            if (item.Accessible && item.Accessible.name === name)
                return item
            var kids = item.children || []
            for (var i = 0; i < kids.length; i++) {
                var r = walk(kids[i]); if (r) return r
            }
            return null
        }
        return walk(tl)
    }
    function test_customContractEmits() {
        tl.closes = 0; tl.zooms = 0
        mouseClick(tl, 6, 6)              // red disc
        compare(tl.closes, 1)
        mouseClick(tl, 46, 6, Qt.LeftButton, Qt.AltModifier)
        compare(tl.zooms, 1)              // Alt = custom zoom, no window touch
        mouseClick(tl, 26, 6, Qt.LeftButton, Qt.ControlModifier)
        compare(tl.closes, 1)             // modified yellow ignored
    }
    function test_menuModelGates() {
        tl.fullScreenEnabled = false; tl.zoomEnabled = false
        var m = tl._zoomMenuModel()
        verify(!m[0].enabled && !m[2].enabled && !m[3].enabled)
        verify(m[4].enabled === (tl._tileItems.length > 0))
        tl.fullScreenEnabled = true; tl.zoomEnabled = true
    }
    function test_disabledGreenAbsorbs() {
        tl.zoomEnabled = false; win.under = 0; tl.zooms = 0
        mouseClick(tl, 46, 6)
        compare(win.under, 0); compare(tl.zooms, 0)
        tl.zoomEnabled = true
    }
    function test_hiddenCopyNotTabbable() {
        verify(!hiddenTl._shown)
        verify(tl._shown)
    }
    function test_keyboardArrowsAndSpaceRelease() {
        var close = disc("Close"); verify(close)
        win.requestActivate(); wait(100)
        close.forceActiveFocus(); verify(close.activeFocus)
        keyClick(Qt.Key_Right)
        var min = disc("Minimise"); tryCompare(min, "activeFocus", true)
        tl.closes = 0; wait(300) // outlast double-click latch
        keyClick(Qt.Key_Left)
        keyPress(Qt.Key_Space)
        compare(tl.closes, 0)             // armed only
        keyRelease(Qt.Key_Space)
        compare(tl.closes, 1)
        keyPress(Qt.Key_Space); keyClick(Qt.Key_Escape)
        keyRelease(Qt.Key_Space)
        compare(tl.closes, 1)             // Esc cancelled
    }
    function test_rightMiddleWheelSwallowed() {
        tl.closes = 0; win.under = 0
        mouseClick(tl, 6, 6, Qt.RightButton)
        mouseClick(tl, 6, 6, Qt.MiddleButton)
        mouseWheel(tl, 6, 6, 0, -120)
        compare(tl.closes, 0); compare(win.under, 0)
    }
}
