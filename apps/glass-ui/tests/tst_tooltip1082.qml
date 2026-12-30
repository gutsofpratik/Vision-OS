// GlassTooltip regression (frontend batch1082, Testing1079 F1-F10):
// foreign text is PlainText, pill is a window overlay clamped /
// flipped inside the window, press dismisses, keyboard focus
// shows it, material is near-opaque frosted, ancestor disable
// hides it, long text wraps capped, no per-instance delayMs.
import QtQuick
import QtTest
import GlassUI
TestCase {
    name: "GlassTooltip1082"; when: windowShown
    Window { id: win; width: 400; height: 300; visible: true
        // Right-edge anchor, preferred side above but no room
        // above (y=8): pill must flip below and clamp left.
        Item { id: anchor; x: 366; y: 8; width: 34; height: 28
            activeFocusOnTab: true
            MouseArea { id: area; anchors.fill: parent
                        hoverEnabled: true }
            GlassTooltip { id: tip
                text: "<b>Bold</b> tray label that is long enough to need clamping"
                shown: area.containsMouse; anchorPressed: area.pressed; above: true }
        }
        Item { id: anchor2; x: 20; y: 200; width: 34; height: 28
            activeFocusOnTab: true
            GlassTooltip { id: tip2; text: "Keyboard label"
                           shown: false; above: true }
        }
    }
    function init() {
        win.requestActivate()
        tryVerify(function() { return win.active })
        Theme.keyboardNavigation = false
        tip.text = "<b>Bold</b> tray label that is long enough to need clamping"
        mouseMove(win, 200, 150)
        wait(80)
    }
    function pill(t) { return findChild(t, "glassTooltipPill") }
    function label(t) { return findChild(t, "glassTooltipLabel") }
    function test_plain_overlay_clamp_flip() {
        mouseMove(anchor, 17, 14); wait(150)
        verify(tip.tipVisible, "hover shows")
        var p = pill(tip), l = label(tip)
        verify(p !== null && l !== null, "pill+label exist")
        compare(l.textFormat, Text.PlainText)
        verify(l.text.indexOf("<b>") === 0, "markup stays literal")
        verify(p.parent === win.contentItem, "window overlay parent")
        verify(p.x >= 0 && p.x + p.width <= win.width,
               "clamped in window x: " + p.x + "+" + p.width)
        verify(p.y >= anchor.y + anchor.height,
               "flipped below anchor, y=" + p.y)
        verify(p.y + p.height <= win.height, "clamped in window y")
        verify(p.color.a >= 0.97, "near-opaque frosted, a=" + p.color.a)
        compare(tip.delayMs, undefined)
    }
    function test_press_dismisses_then_rehover() {
        mouseMove(anchor, 17, 14); wait(120)
        verify(tip.tipVisible, "shown before press")
        mousePress(anchor, 17, 14); wait(80)
        verify(!tip.tipVisible, "press dismisses")
        mouseRelease(anchor, 17, 14); wait(80)
        verify(!tip.tipVisible, "stays dismissed under cursor")
        mouseMove(win, 200, 150); wait(80)
        mouseMove(anchor, 17, 14); wait(120)
        verify(tip.tipVisible, "re-hover shows again")
        mouseMove(win, 200, 150); wait(80)
    }
    function test_keyboard_focus_shows() {
        Theme.keyboardNavigation = true
        anchor2.forceActiveFocus(); wait(150)
        verify(tip2.tipVisible, "keyboard focus shows label")
        anchor2.focus = false; wait(80)
        verify(!tip2.tipVisible, "focus loss hides")
    }
    function test_ancestor_disable_hides() {
        mouseMove(anchor, 17, 14); wait(120)
        verify(tip.tipVisible, "shown")
        anchor.enabled = false; wait(80)
        verify(!tip.tipVisible, "disabled ancestor hides")
        anchor.enabled = true
        mouseMove(win, 200, 150); wait(80)
    }
    function test_long_text_wraps_capped() {
        tip.text = "word ".repeat(120)
        mouseMove(anchor, 17, 14); wait(150)
        var p = pill(tip), l = label(tip)
        verify(tip.tipVisible, "shown")
        verify(p.width <= Theme.tooltipMaxW + 16,
               "width capped: " + p.width)
        verify(p.height > Theme.tooltipH,
               "wrapped taller than one line: " + p.height)
        verify(l.lineCount <= 3, "max 3 lines: " + l.lineCount)
        verify(p.x + p.width <= win.width
               && p.y + p.height <= win.height, "still in window")
        mouseMove(win, 200, 150); wait(80)
    }
}
