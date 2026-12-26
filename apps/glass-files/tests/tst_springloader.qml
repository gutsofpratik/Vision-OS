import QtQuick
import QtTest
// Spring-loaded folders state machine (qml/SpringLoader.qml):
// arm -> open after the delay, drag-leave/Escape/drop cancel,
// folder-to-folder replaces, Trash/current folder never spring,
// Columns opener instead of navigate, Space opens at once.
// Run via tests/run-springload-test.sh (qmltestrunner, offscreen).
TestCase {
    id: tc
    name: "SpringLoader"

    property var loader: null
    property var model: null
    property var opened: []
    property var cancelled: []

    function init() {
        var comp = Qt.createComponent(
            Qt.resolvedUrl("../qml/SpringLoader.qml"))
        verify(comp.status === Component.Ready,
               "SpringLoader loads: " + comp.errorString())
        loader = comp.createObject(tc)
        loader.delayMs = 60
        opened = []; cancelled = []
        loader.opened.connect(function(p) { tc.opened.push(p) })
        loader.cancelled.connect(function(p) { tc.cancelled.push(p) })
        model = mockFactory.createObject(tc)
    }
    // Duck-typed pane model: path + navigate + standardPath,
    // the exact surface SpringLoader touches.
    Component {
        id: mockFactory
        QtObject {
            property string path: "/home/user"
            property var navigated: []
            function navigate(p) { navigated.push(p); path = p }
            function standardPath(kind) {
                return kind === "trash"
                    ? "/home/user/.local/share/Trash/files" : "" }
        }
    }
    function cleanup() {
        if (loader) loader.destroy()
        if (model) model.destroy()
        loader = null; model = null
    }

    function test_opensAfterDelay() {
        verify(loader.arm("/home/user/Documents", model))
        verify(loader.armed)
        compare(model.navigated.length, 0)
        tryCompare(model, "path", "/home/user/Documents", 1000)
        compare(opened, ["/home/user/Documents"])
        verify(!loader.armed)
    }
    function test_dragLeaveCancels() {
        verify(loader.arm("/home/user/Documents", model))
        loader.disarm("/home/user/Documents", model)
        verify(!loader.armed)
        wait(150)
        compare(model.navigated.length, 0)
        compare(cancelled, ["/home/user/Documents"])
    }
    function test_escapeCancels() {
        verify(loader.arm("/home/user/Documents", model))
        loader.cancel()
        wait(150)
        compare(model.navigated.length, 0)
        compare(cancelled, ["/home/user/Documents"])
    }
    function test_dropCommitCancelsSilently() {
        verify(loader.arm("/home/user/Documents", model))
        loader.commit()
        wait(150)
        compare(model.navigated.length, 0)
        compare(cancelled.length, 0)
    }
    function test_folderToFolderReplaces() {
        verify(loader.arm("/home/user/Documents", model))
        verify(loader.arm("/home/user/Pictures", model))
        // Leaving the first folder after entering the second
        // must not cancel the second.
        loader.disarm("/home/user/Documents", model)
        verify(loader.armed)
        tryCompare(model, "path", "/home/user/Pictures", 1000)
        compare(opened, ["/home/user/Pictures"])
    }
    function test_currentFolderAndTrashNeverSpring() {
        verify(!loader.arm("/home/user", model))
        verify(!loader.arm(
            "/home/user/.local/share/Trash/files", model))
        verify(!loader.arm("", model))
        verify(!loader.arm("/home/user/Documents", null))
        verify(!loader.armed)
        wait(150)
        compare(model.navigated.length, 0)
    }
    function test_columnsOpenerInsteadOfNavigate() {
        var calls = []
        verify(loader.arm("/home/user/Documents", model,
                          function() { calls.push("open") }))
        tryCompare(tc, "opened", ["/home/user/Documents"], 1000)
        compare(calls, ["open"])
        compare(model.navigated.length, 0)
    }
    function test_spaceOpensImmediately() {
        loader.delayMs = 60000
        verify(loader.arm("/home/user/Documents", model))
        loader.fireNow()
        compare(model.path, "/home/user/Documents")
        verify(!loader.armed)
    }
    function test_rearmSameTargetDoesNotRestart() {
        loader.delayMs = 120
        verify(loader.arm("/home/user/Documents", model))
        wait(80)
        // Overlap echo re-arm: the original deadline stands.
        verify(loader.arm("/home/user/Documents", model))
        tryCompare(model, "path", "/home/user/Documents", 80)
    }
    function test_drillDownRearms() {
        verify(loader.arm("/home/user/Documents", model))
        tryCompare(model, "path", "/home/user/Documents", 1000)
        // Now inside it, hovering a subfolder arms again.
        verify(loader.arm("/home/user/Documents/Reports", model))
        tryCompare(model, "path",
                   "/home/user/Documents/Reports", 1000)
        compare(opened.length, 2)
    }

    function test_surfaceOnlyAndElapsed() {
        var surfA = Qt.createQmlObject("import QtQuick; Item {}", tc)
        var surfB = Qt.createQmlObject("import QtQuick; Item {}", tc)
        loader.delayMs = 400
        verify(loader.arm("/home/user/Documents", model, null, surfA))
        verify(loader.isPendingSurface(surfA))
        verify(!loader.isPendingSurface(surfB))
        wait(120)
        var f = loader.elapsedFraction()
        verify(f > 0.1 && f < 0.9, "elapsed mid-arm: " + f)
        verify(loader.remainingMs() > 0
               && loader.remainingMs() < 400)
        // Re-arm same target on another surface moves the bar
        // without restarting the delay.
        verify(loader.arm("/home/user/Documents", model, null, surfB))
        verify(loader.isPendingSurface(surfB))
        verify(loader.elapsedFraction() >= f)
        loader.cancel()
        verify(!loader.isPendingSurface(surfB))
        verify(!loader.isCompletedSurface(surfB))
        surfA.destroy(); surfB.destroy()
    }
    function test_delayClamped() {
        loader.delayMs = 0
        compare(loader.effectiveDelayMs, 50)
        loader.delayMs = 99999
        compare(loader.effectiveDelayMs, 3000)
        loader.delayMs = 60
        compare(loader.effectiveDelayMs, 60)
    }
    function test_completedFlashThenClears() {
        var surf = Qt.createQmlObject("import QtQuick; Item {}", tc)
        verify(loader.arm("/home/user/Documents", model, null, surf))
        loader.fireNow()
        verify(loader.isCompletedSurface(surf))
        compare(opened.length, 1)
        wait(300)
        verify(!loader.isCompletedSurface(surf))
        surf.destroy()
    }
}
