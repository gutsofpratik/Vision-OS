import QtQuick
import QtTest
import GlassShell
// Spotlight proper menu (Dec 23, video f-0049..f-0056):
// first-run onboarding Continue card, Cmd/Ctrl+1..4
// locations at rest, "/" filter, Up history recall,
// mode toggle. Runs against the built GlassShell module
// (qmltestrunner -import <build>/glass-shell -input ...).
TestCase {
    name: "Spotlight"; when: windowShown
    Component { id: comp; SearchOverlay {} }
    function collect(item, out) {
        if (!item || out.indexOf(item) >= 0) return
        out.push(item)
        var ch = item.children || []
        for (var i = 0; i < ch.length; i++) collect(ch[i], out)
        var d = item.data || []
        for (var j = 0; j < d.length; j++)
            if (d[j] !== item) collect(d[j], out)
    }
    function findField(win) {
        var all = []; collect(win.contentItem, all)
        return all.filter(function(o) {
            return o.placeholder !== undefined
                && o.glyphName !== undefined })[0]
    }
    function test_onboarding_modes_filter_history() {
        ShellPrefs.setString("search/intro-seen", "")
        ShellPrefs.setString("search/history",
                             JSON.stringify(["calculator"]))
        var win = createTemporaryObject(comp, this); verify(win)
        ShellState.showPanel("search")
        waitForRendering(win.contentItem); wait(600)
        // First open: onboarding card, expanded, no results.
        compare(win.introOpen, true)
        compare(win.expanded, true)
        compare(win.results.length, 0)
        var field = findField(win); verify(field)
        field.forceActiveFocus(); wait(200)
        // Enter = Continue: card dismisses, seen persisted,
        // resting capsule + chips (not expanded).
        keyClick(Qt.Key_Return); wait(600)
        compare(win.introOpen, false)
        compare(ShellPrefs.getString("search/intro-seen", ""), "1")
        compare(win.expanded, false)
        // Cmd/Ctrl+1 at rest enters Applications (grid).
        keyClick(Qt.Key_1, Qt.ControlModifier); wait(500)
        compare(win.mode, "apps")
        compare(win.appsGrid, true)
        compare(field.text, "")
        // Same key toggles back to the capsule.
        keyClick(Qt.Key_1, Qt.ControlModifier); wait(500)
        compare(win.mode, "")
        compare(win.expanded, false)
        // "/" filter lists the four locations.
        keyClick(Qt.Key_Slash); wait(500)
        compare(win.mode, "filter")
        compare(win.results.length, 4)
        compare(win.results[0].label, "Applications")
        // Down + Enter enters Files.
        keyClick(Qt.Key_Down); wait(200)
        keyClick(Qt.Key_Return); wait(500)
        compare(win.mode, "files")
        compare(field.text, "")
        // Toggle Files off, then Up recalls recent search.
        keyClick(Qt.Key_2, Qt.ControlModifier); wait(500)
        compare(win.mode, "")
        keyClick(Qt.Key_Up); wait(500)
        compare(field.text, "calculator")
        // Esc closes.
        keyClick(Qt.Key_Escape); wait(400)
        compare(ShellState.searchOpen, false)
    }
}
