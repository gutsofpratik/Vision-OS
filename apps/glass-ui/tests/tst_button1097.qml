import QtQuick
import QtTest
import GlassUI
// Frontend batch1097 runtime test (Testing1094 F1-F10).
// Run via run-button1097-test.sh (stages a GlassUI module).
Item {
    id: root; width: 400; height: 300
    property int behind: 0
    MouseArea { anchors.fill: parent; onClicked: root.behind++ }
    GlassButton { id: btn; x: 50; y: 50; label: "Delete"
                  property int clicks: 0
                  onClicked: clicks++ }
    GlassButton { id: empty; x: 50; y: 110; label: "" }
    GlassButton { id: markup; x: 50; y: 160
                  label: "<b>Bold</b>\nsecond line" }
    TestCase {
        name: "button1097"; when: windowShown
        function test_disabledSwallows() {
            btn.enabled = false
            mouseClick(btn, btn.width / 2, btn.height / 2)
            compare(btn.clicks, 0); compare(root.behind, 0)
            mouseClick(btn, btn.width / 2, btn.height / 2,
                       Qt.RightButton)
            compare(root.behind, 0)
            btn.enabled = true
        }
        function test_doubleClickOnce() {
            btn.clicks = 0
            mouseClick(btn, btn.width / 2, btn.height / 2)
            mouseClick(btn, btn.width / 2, btn.height / 2)
            compare(btn.clicks, 1)
        }
        function test_spaceReturnOnce() {
            btn.clicks = 0; btn._lastActivateMs = 0
            btn.forceActiveFocus()
            keyPress(Qt.Key_Space); keyClick(Qt.Key_Return)
            keyRelease(Qt.Key_Space)
            compare(btn.clicks, 1)
        }
        function test_disabledFocusedSwallowsKeys() {
            btn.clicks = 0; btn._lastActivateMs = 0
            btn.forceActiveFocus(); btn.enabled = false
            keyClick(Qt.Key_Return); keyClick(Qt.Key_Space)
            compare(btn.clicks, 0)
            btn.enabled = true
        }
        function test_hiddenDropsFocus() {
            btn.forceActiveFocus(); verify(btn.activeFocus)
            btn.visible = false
            verify(!btn.activeFocus)
            btn.visible = true
        }
        function test_emptyNoTabStop() {
            verify(!empty.activeFocusOnTab)
            compare(empty.Accessible.name, "Button")
        }
        function test_markupLiteral() {
            compare(markup.Accessible.name,
                    "<b>Bold</b>\nsecond line")
            verify(markup.implicitWidth <= 350)
        }
        function test_atDescription() {
            btn.primary = true; btn.danger = true
            verify(btn.Accessible.description.indexOf("Default") >= 0)
            verify(btn.Accessible.description.indexOf("Destructive") >= 0)
            btn.primary = false; btn.danger = false
        }
    }
}
