import QtQuick
import QtTest
// SpringProgress bar (qml/SpringProgress.qml): create-while-
// active starts at elapsed (never full early), only the arming
// surface lights, cancel clears instantly, completion flashes
// full, narrow widths stay clamped. Needs the GlassUI QML
// module (build/prefix) for Theme; run via
// tests/run-springprogress-test.sh.
TestCase {
    id: tc
    name: "SpringProgress"
    width: 300; height: 200

    property var loader: null
    property var model: null
    Component {
        id: mockFactory
        QtObject {
            property string path: "/home/user"
            function navigate(p) { path = p }
            function standardPath(kind) { return "" }
        }
    }
    function makeLoader() {
        var comp = Qt.createComponent(
            Qt.resolvedUrl("../qml/SpringLoader.qml"))
        verify(comp.status === Component.Ready, comp.errorString())
        loader = comp.createObject(tc)
        loader.delayMs = 600
        model = mockFactory.createObject(tc)
    }
    function makeBar(surface, w) {
        var comp = Qt.createComponent(
            Qt.resolvedUrl("../qml/SpringProgress.qml"))
        verify(comp.status === Component.Ready, comp.errorString())
        return comp.createObject(tc, { loader: loader,
            surface: surface, label: "Documents",
            width: w || 200 })
    }
    function cleanup() {
        if (loader) loader.destroy()
        if (model) model.destroy()
        loader = null; model = null
    }
    function test_createWhileActiveNotFull() {
        makeLoader()
        var surf = Qt.createQmlObject("import QtQuick; Item {}", tc)
        verify(loader.arm("/home/user/Documents", model, null, surf))
        wait(200)
        var bar = makeBar(surf)
        verify(bar.active)
        verify(bar.fraction > 0.1 && bar.fraction < 0.9,
               "elapsed fraction, not full: " + bar.fraction)
        loader.cancel()
        compare(bar.fraction, 0)
        bar.destroy(); surf.destroy()
    }
    function test_onlyArmingSurfaceLights() {
        makeLoader()
        var a = Qt.createQmlObject("import QtQuick; Item {}", tc)
        var b = Qt.createQmlObject("import QtQuick; Item {}", tc)
        verify(loader.arm("/home/user/Documents", model, null, a))
        var barA = makeBar(a); var barB = makeBar(b)
        verify(barA.active); verify(!barB.active)
        compare(barB.fraction, 0)
        loader.fireNow()
        verify(barA.completed); compare(barA.fraction, 1)
        verify(!barB.completed)
        barA.destroy(); barB.destroy(); a.destroy(); b.destroy()
    }
    function test_narrowWidthClamped() {
        makeLoader()
        var surf = Qt.createQmlObject("import QtQuick; Item {}", tc)
        verify(loader.arm("/home/user/Documents", model, null, surf))
        var bar = makeBar(surf, 10)
        wait(150)
        var fill = findChild(bar, "springFill")
        var track = findChild(bar, "springTrack")
        verify(fill !== null && track !== null)
        verify(fill.width >= 0 && fill.width <= 10)
        verify(track.width >= 0 && track.width <= 10)
        verify(fill.radius <= fill.width / 2 + 0.001)
        loader.cancel()
        bar.destroy(); surf.destroy()
    }
}
