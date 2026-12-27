// Frontend batch1092 runtime checks (Testing1089 F1-F10).
// Needs the GlassUI module built; see run-toggle1092-test.sh.
// Harness only -- not VM proof.
import QtQuick
import QtQuick.Window
import QtTest
import GlassUI

TestCase {
    name: "GlassToggle1092"; when: windowShown
    Window { id: win; width: 320; height: 240; visible: true
        GlassToggle { id: tgl; x: 20; y: 20; label: "Wi-Fi"
            on: false
            onToggled: v => tgl.on = v }
        GlassToggle { id: unnamed; x: 20; y: 70; on: true }
        GlassToggle { id: narrow; x: 20; y: 120; width: 16
            label: "Narrow" }
    }
    function test_at_name_fallback() {
        compare(tgl.Accessible.name, "Wi-Fi")
        verify(unnamed.Accessible.name.length > 0, "fallback name")
        verify(tgl.Accessible.checkable, "checkable")
    }
    function test_space_commits_on_release_no_repeat() {
        tgl.on = false
        tgl.forceActiveFocus()
        keyPress(Qt.Key_Space)
        compare(tgl.on, false) // held, not yet committed
        keyRelease(Qt.Key_Space)
        compare(tgl.on, true)
    }
    function test_arrows_and_home_end() {
        tgl.forceActiveFocus()
        keyClick(Qt.Key_Left); compare(tgl.on, false)
        keyClick(Qt.Key_Right); compare(tgl.on, true)
        keyClick(Qt.Key_Home); compare(tgl.on, false)
        keyClick(Qt.Key_End); compare(tgl.on, true)
        keyClick(Qt.Key_Return); compare(tgl.on, false)
    }
    function test_click_and_right_click() {
        tgl.on = false
        mouseClick(tgl, 20, 12, Qt.RightButton)
        compare(tgl.on, false) // swallowed, never toggles
        mouseClick(tgl, 20, 12, Qt.LeftButton)
        compare(tgl.on, true)
    }
    function test_narrow_travel_clamped() {
        verify(narrow._travel >= 0, "travel never negative")
    }
    function test_disable_drops_focus() {
        tgl.enabled = true
        tgl.forceActiveFocus()
        verify(tgl.activeFocus, "focused")
        tgl.enabled = false
        verify(!tgl.activeFocus, "focus dropped on disable")
        tgl.enabled = true
    }
}
