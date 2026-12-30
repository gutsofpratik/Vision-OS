// Run the actual Dock.qml hit-test and scale bindings over a pointer sweep.
const fs = require("node:fs")
const assert = require("node:assert/strict")
const src = fs.readFileSync(__dirname + "/../qml/Dock.qml", "utf8")
const body = name => src.split(name)[1].split("\n    }")[0].split("{").slice(1).join("{")
const peak = new Function("win", "Theme", body("readonly property real peakCentre:"))
const scale = new Function("win", "centreX", body("function scaleFor(centreX)"))
for (const pitch of [37, 50.5, 88]) {
    const win = {pitch, cellWidth: pitch - 4, rowOrigin: pitch, magAmp: .6,
        entries: Array(9), magnify: true,
        cellCentre: i => (1 + i) * pitch,
        stackCentre: i => (10 + i) * pitch + 9}
    const centres = Array.from({length: 9}, (_, i) => win.cellCentre(i))
        .concat([win.stackCentre(0), win.stackCentre(1)])
    for (let x = -1; x < 12 * pitch; ++x) {
        win.pointerX = x
        win.peakCentre = peak(win, {reduceMotion: false})
        const zoomed = centres.filter(c => scale(win, c) > 1)
        assert.deepEqual(zoomed, centres.filter(c => Math.abs(c-x) <= win.cellWidth/2))
        assert.ok(zoomed.length <= 1)
    }
    win.pointerX = pitch
    assert.ok(peak(win, {reduceMotion: true}) < 0)
    win.magnify = false
    assert.ok(peak(win, {reduceMotion: false}) < 0)
}
console.log("PASS Dock pointer sweep")
