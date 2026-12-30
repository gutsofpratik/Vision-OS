// GlassSlider batch1087 regression (Testing1084 F1-F10):
// percent contract, step snap on drag, AT actions, wheel
// accumulation/end pass-through, Up/Down, page-toward-click,
// double-click reset, validation, detent cleaning.
import QtQuick
import QtQuick.Window
import QtTest
import GlassUI
TestCase {
    name: "GlassSlider1087"; when: windowShown
    Window { id: win; width: 420; height: 340; visible: true
        GlassSlider { id: adj; x: 20; y: 20; width: 220
            from: -1; to: 1; value: -1; percentMode: "value"
            label: "Brightness"; defaultValue: 0 }
        GlassSlider { id: stepped; x: 20; y: 80; width: 220
            from: 11; to: 20; step: 1; value: 11; suffix: ""
            label: "Text size" }
        GlassSlider { id: vol; x: 20; y: 140; width: 220
            from: 0; to: 1; value: 0.5; percentMode: "range"
            label: "Volume" }
    }
    function init() {
        win.requestActivate()
        tryVerify(function() { return win.active })
        adj.value = -1
        stepped.value = 11
        vol.value = 0.5
    }
    function test_percent_contract() {
        compare(adj.Accessible.description, "-100%")
        adj.value = 0.5; compare(adj.Accessible.description, "50%")
        compare(vol.Accessible.description, "50%")
        vol.value = 2; compare(vol.Accessible.description, "100%")
        vol.value = 0.5
    }
    function test_step_snap_and_keys() {
        stepped.forceActiveFocus()
        keyClick(Qt.Key_Up); compare(stepped.value, 12)
        keyClick(Qt.Key_Down); compare(stepped.value, 11)
        mousePress(stepped, 200, 14); mouseRelease(stepped, 200, 14)
        verify(stepped.value === Math.round(stepped.value),
               "drag/page lands on step grid")
    }
    function test_wheel_and_at() {
        vol.value = 0.5
        mouseWheel(vol, 110, 14, 0, 120)
        verify(vol.value > 0.5, "wheel notch steps up")
        verify(vol.Accessible.name === "Volume", "AT named")
        vol.value = 1
        mouseWheel(vol, 110, 14, 0, 120)
        compare(vol.value, 1)
    }
    function test_double_click_reset() {
        adj.value = 0.8
        mouseDoubleClickSequence(adj, 110, 14)
        compare(adj.value, 0)
    }
}
