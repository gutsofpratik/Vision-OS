// batch1177: GlassIconButton whole surface (Testing batch1174
// F1-F10). Real click/hover/drag/keyboard events via QtTest.
// Needs the GlassUI module on the import path (built prefix,
// same contract as tst_scrollbar.qml / run-scrollbar-test.sh).
import QtQuick
import QtQuick.Window
import QtTest
import GlassUI

TestCase {
    name: "GlassIconButtonBatch1177"; when: windowShown
    property var counts: ({})
    function bump(k) { counts[k] = (counts[k] || 0) + 1 }
    function n(k) { return counts[k] || 0 }
    function tipOf(item) {
        for (var i = 0; i < item.children.length; i++) {
            var c = item.children[i]
            if (c.objectName === "glassTooltip") return c
            var r = tipOf(c); if (r) return r
        }
        return null
    }
    function ringOf(item) {
        for (var i = 0; i < item.children.length; i++)
            if (item.children[i].objectName === "focusRing")
                return item.children[i]
        return null
    }

    Window { id: win; width: 640; height: 320; visible: true
        MouseArea { id: under; anchors.fill: parent; z: -1
            acceptedButtons: Qt.LeftButton | Qt.RightButton
                | Qt.MiddleButton | Qt.BackButton | Qt.ForwardButton
            onClicked: mouse => {
                if (mouse.button === Qt.RightButton) bump("underRight")
                else if (mouse.button === Qt.MiddleButton) bump("underMiddle")
                else if (mouse.button === Qt.BackButton) bump("underBack")
                else if (mouse.button === Qt.ForwardButton) bump("underForward")
                else bump("underLeft") } }
        Row { id: toolbar; x: 10; y: 10; spacing: 16
            GlassIconButton { id: btnA; label: "Alpha"
                onClicked: bump("a") }
            GlassIconButton { id: btnB; label: "Beta"; selected: true
                onClicked: bump("b") }
            Item { id: hiddenWrap; width: 34; height: 28; opacity: 0
                GlassIconButton { id: btnHidden; label: "Hidden"
                    onClicked: bump("hidden") } }
        }
        GlassIconButton { id: contentBtn; x: 10; y: 220; label: "Content"
            onClicked: bump("content") }
        GlassIconButton { id: invisBtn; x: 200; y: 80; label: "Reveal"
            opacity: invisBtn.activeFocus ? 1 : 0
            onClicked: bump("invis") }
        GlassIconButton { id: disabledBtn; x: 260; y: 80; label: "Save"
            enabled: false
            accessibleDescription: "No document open"
            onClicked: bump("disabled") }
        GlassIconButton { id: longBtn; x: 320; y: 80; label: "History"
            onClicked: bump("longClick")
            onLongPressed: bump("longPress") }
        GlassIconButton { id: plainBtn; x: 380; y: 80; label: "Plain"
            onClicked: bump("plain") }
        GlassIconButton { id: wsBtn; x: 440; y: 80; label: "   "
            icon: "chevron-left"; toolTip: "   "
            onClicked: bump("ws") }
        GlassIconButton { id: suffixBtn; x: 500; y: 80; label: "Toggle"
            toolTipSuffix: "Ctrl+S"
            onClicked: bump("suffix") }
        GlassIconButton { id: noKbBtn; x: 560; y: 80; label: "Next"
            keyboardFocusable: false
            onClicked: bump("nokb") }
    }

    function init() {
        counts = {}
        win.requestActivate()
        Theme.reduceMotion = false
        mouseMove(win, 320, 300)
        contentBtn.forceActiveFocus()
        wait(30)
    }

    // F1: opacity:0 self is mouse/AT inert, Tab arrival reveals.
    function test_f1_invisible_inert_but_tab_reveals() {
        compare(invisBtn.opacity, 0)
        mouseClick(invisBtn, 17, 14)
        compare(n("invis"), 0, "invisible button must not click")
        verify(!invisBtn.Accessible.focusable || !invisBtn.activeFocus)
        btnB.forceActiveFocus(); wait(30)
        keyClick(Qt.Key_Tab); wait(30)
        // Tab order may pass other stops; walk until Reveal or give up.
        var guard = 0
        while (!invisBtn.activeFocus && guard++ < 12) {
            keyClick(Qt.Key_Tab); wait(20) }
        verify(invisBtn.activeFocus, "Tab reaches reveal-on-focus button")
        compare(invisBtn.opacity, 1)
        keyClick(Qt.Key_Space); wait(30)
        compare(n("invis"), 1)
    }
    function test_f1_hidden_ancestor_never_focused() {
        verify(!btnHidden.activeFocusOnTab,
               "opacity:0 ancestor removes Tab stop")
        mouseClick(btnHidden, 17, 14)
        compare(n("hidden"), 0)
    }

    // F2: right/back/forward fall through, middle owned inert.
    function test_f2_secondary_fallthrough_middle_inert() {
        mouseClick(btnA, 17, 14, Qt.RightButton); wait(30)
        compare(n("underRight"), 1, "right-click reaches content below")
        mouseClick(btnA, 17, 14, Qt.BackButton); wait(30)
        compare(n("underBack"), 1, "mouse Back reaches content below")
        mouseClick(btnA, 17, 14, Qt.ForwardButton); wait(30)
        compare(n("underForward"), 1)
        mouseClick(btnA, 17, 14, Qt.MiddleButton); wait(30)
        compare(n("underMiddle"), 0, "middle owned inertly")
        compare(n("a"), 0)
    }

    // F3: long-press opt-in suppresses release click, left only;
    // no opt-in slow press still activates exactly once.
    function test_f3_longpress() {
        verify("longPressEnabled" in longBtn, "longPressEnabled opt-in")
        longBtn.longPressEnabled = true
        mouseMove(longBtn, 17, 14); wait(30)
        mousePress(longBtn, 17, 14); wait(650)
        mouseRelease(longBtn, 17, 14); wait(30)
        compare(n("longPress"), 1)
        compare(n("longClick"), 0, "release click suppressed")
        mouseClick(longBtn, 17, 14); wait(30)
        compare(n("longClick"), 1, "next normal click works")
        mouseMove(plainBtn, 17, 14); wait(30)
        mousePress(plainBtn, 17, 14); wait(650)
        mouseRelease(plainBtn, 17, 14); wait(30)
        compare(n("plain"), 1, "slow press without opt-in activates")
    }

    // F4: selected is AT checkable/checked; pressed fill wins
    // over selected even under Reduce Motion.
    function test_f4_selected_at_and_press_feedback() {
        verify(btnB.Accessible.checkable, "selected is checkable")
        verify(btnB.Accessible.checked, "selected is checked")
        Theme.reduceMotion = true
        var rest = btnB.color.toString()
        mouseMove(btnB, 17, 14); wait(30)
        mousePress(btnB, 17, 14); wait(50)
        verify(btnB.color.toString() !== rest,
               "pressed selected fill changes (Reduce Motion)")
        mouseRelease(btnB, 17, 14); wait(30)
        compare(n("b"), 1)
    }

    // F5: held Space + mouse click fires once; Space+Return
    // chord fires once on last release; Esc cancels.
    function test_f5_held_key_no_double_fire() {
        btnA.forceActiveFocus(); wait(30)
        keyPress(Qt.Key_Space); wait(30)
        mouseClick(btnA, 17, 14); wait(30)
        keyRelease(Qt.Key_Space); wait(30)
        compare(n("a"), 1, "Space+click = one activation")
        counts = {}
        btnA.forceActiveFocus(); wait(30)
        keyPress(Qt.Key_Space); wait(20)
        keyPress(Qt.Key_Return); wait(20)
        keyRelease(Qt.Key_Space); wait(20)
        compare(n("a"), 0, "chord does not fire mid-gesture")
        keyRelease(Qt.Key_Return); wait(30)
        compare(n("a"), 1, "chord fires once on last release")
        counts = {}
        btnA.forceActiveFocus(); wait(30)
        keyPress(Qt.Key_Space); wait(20)
        keyClick(Qt.Key_Escape); wait(20)
        keyRelease(Qt.Key_Space); wait(30)
        compare(n("a"), 0, "Esc cancels held key")
    }

    // F6: arrows stay in the toolbar row, never escape to
    // content or the hidden-ancestor button; Home/End scoped.
    function test_f6_arrow_scope() {
        btnA.forceActiveFocus(); wait(30)
        keyClick(Qt.Key_Right); wait(30)
        verify(btnB.activeFocus, "Right moves within toolbar")
        keyClick(Qt.Key_Right); wait(30)
        verify(btnB.activeFocus,
               "Right at end stays (no escape to content/hidden)")
        keyClick(Qt.Key_Down); wait(30)
        verify(btnB.activeFocus, "Down stays in toolbar row")
        keyClick(Qt.Key_Home); wait(30)
        verify(btnA.activeFocus, "Home = first in toolbar")
        keyClick(Qt.Key_End); wait(30)
        verify(btnB.activeFocus, "End = last visible in toolbar")
        keyClick(Qt.Key_Left); wait(30)
        verify(btnA.activeFocus)
    }

    // F7: disabled shows name+reason help tag on hover, AT can
    // focus it but not press it; keyboardFocusable:false is
    // not AT-focusable (press gate covered statically).
    function test_f7_disabled_help_and_at() {
        mouseMove(disabledBtn, 17, 14); wait(80)
        var tip = tipOf(disabledBtn)
        verify(tip && tip.shown, "disabled help tag shows on hover")
        verify(tip.text.indexOf("Save") >= 0
               && tip.text.indexOf("No document open") >= 0,
               "help tag names button + reason: " + tip.text)
        verify(disabledBtn.Accessible.focusable,
               "disabled reason AT-reachable")
        verify(!disabledBtn.activeFocusOnTab, "disabled not a Tab stop")
        mouseClick(disabledBtn, 17, 14); wait(30)
        compare(n("disabled"), 0)
        verify(!noKbBtn.Accessible.focusable,
               "keyboardFocusable:false not AT-focusable")
        verify(!noKbBtn.activeFocusOnTab)
    }

    // F8: whitespace naming falls back, suffix spacing, type-ahead.
    function test_f8_naming_suffix_typeahead() {
        verify(wsBtn.Accessible.name.trim().length > 0,
               "whitespace label still names the button: '"
               + wsBtn.Accessible.name + "'")
        mouseMove(suffixBtn, 17, 14); wait(80)
        var tip = tipOf(suffixBtn)
        verify(tip && tip.text === "Toggle  Ctrl+S",
               "suffix separated: '" + (tip ? tip.text : "") + "'")
        btnA.forceActiveFocus(); wait(30)
        keyClick(Qt.Key_B); wait(30)
        verify(btnB.activeFocus, "typing B jumps to Beta in toolbar")
    }

    // F9: true-pill radius, ring token outside fill, squeezed
    // button leaves the Tab chain.
    function test_f9_geometry_ring_min_size() {
        compare(btnA.radius, btnA.height / 2)
        wait(120) // past mouse-focus stamp: ring is keyboard-only
        btnA.forceActiveFocus(); wait(30)
        var ring = ringOf(btnA)
        verify(ring && ring.visible, "focus ring present")
        compare(ring.border.width, Theme.focusRingWidth)
        verify(ring.x < 0 && ring.y < 0, "ring sits outside the fill")
        var w = plainBtn.width
        plainBtn.width = 0; wait(30)
        verify(!plainBtn.activeFocusOnTab,
               "0px button not Tab-focusable")
        plainBtn.width = w; wait(30)
    }

    // F10: hover fill is the glassAlpha capsule token (Clear
    // truly clear, never a milky white veil), rest transparent.
    function test_f10_material() {
        compare(btnA.color.a, 0, "rest is transparent/clear")
        mouseMove(btnA, 17, 14); wait(80)
        verify(Qt.colorEqual(btnA.color, Theme.capsule),
               "hover = Theme.capsule, got " + btnA.color)
        mousePress(btnA, 17, 14); wait(50)
        verify(Qt.colorEqual(btnA.color, Theme.sidebarSelectionHover),
               "pressed fill token, got " + btnA.color)
        // Drag off: un-highlight, release outside never fires.
        mouseMove(win, 320, 300); wait(50)
        mouseRelease(win, 320, 300); wait(30)
        compare(n("a"), 0, "drag-off release does not fire")
    }
}
