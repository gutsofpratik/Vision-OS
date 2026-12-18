pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassCalculator
// Calculator — macOS-grammar redesign (Pratik refs Dec 18): compact dark
// window, traffic lights + history-sidebar toggle top-left, circular
// mode button top-right opening Basic / Scientific / Programmer /
// Convert / RPN Mode / Math Notes. Right-aligned display, circular
// keys: light-grey functions, dark digits, orange operators. Scientific
// widens to oval keys; Programmer adds the binary strip, ASCII/Unicode
// and base selector with hex + logic keys and REAL parenthesis grouping
// (a context stack: "(2+3)×4" groups, "=" auto-closes). Real C++ parser
// (no eval), live preview, DEG/RAD, memory, persistent tape, exact
// converter, real RPN stack, real 32-bit programmer arithmetic, Math
// Notes lines evaluated live by the same parser and persisted with the
// tape/memory/mode in QSettings. Fixed-size window like the reference:
// green + fullscreen discs greyed, no resize/maximise (GlassWindow
// resizable:false). Mode menu is the shared GlassContextMenu.
// Original layout code, no assets.
GlassWindow {
    id: win
    width: 268; height: 452; visible: true; title: qsTr("Calculator")
    minimumWidth: 260; minimumHeight: 380
    color: "transparent"
    toolbarHeight: 44
    resizable: false // fixed-size utility window, per reference

    property string mode: "basic" // basic|scientific|programmer|convert|notes
    property bool rpn: false
    property bool degrees: true
    property bool second: false
    property bool showTape: false
    property bool menuOpen: false
    property string expr: ""
    property string resultText: "0"
    property string lastRaw: "0"
    property string previewText: ""
    property string errorText: ""
    property bool justEvaluated: false
    property string pendingOp: ""
    property var rpnStack: []
    property string rpnEntry: ""

    // ---- programmer state (signed 32-bit, like the reference) ----
    property int progBase: 16
    property int progValue: 0
    property string progEntry: ""
    property string progPending: ""
    property int progAcc: 0
    property bool progFresh: true
    property bool showBinary: true
    property bool progUnicode: false
    property var progStack: [] // [{acc, op}] parenthesis contexts
    property bool demoSeed: false // screenshot QA: never persist seed state
    property bool notesReady: false // gate notes persistence until restore

    // ---- converter state ----
    property string category: "Length"
    property string fromUnit: "km"
    property string toUnit: "mi"
    property string convertResult: ""
    property string convertFormula: ""

    readonly property int tapeW: showTape ? 248 : 0
    function baseSize() {
        if (mode === "scientific") return { w: 693, h: 408 }
        if (mode === "programmer") return { w: 534, h: showBinary ? 588 : 506 }
        if (mode === "convert") return { w: 680, h: 540 }
        if (mode === "notes") return { w: 540, h: 520 }
        return { w: 268, h: 452 }
    }
    function applySize() {
        if (win.isMaximised || win.isFullScreen) return
        var s = baseSize()
        win.width = s.w + tapeW
        win.height = s.h
    }
    function savePrefs() {
        if (win.demoSeed) return
        Calc.prefSet("mode", win.mode); Calc.prefSet("degrees", win.degrees)
        Calc.prefSet("rpn", win.rpn); Calc.prefSet("progBase", win.progBase)
        Calc.prefSet("showBinary", win.showBinary)
        Calc.prefSet("showTape", win.showTape)
        Calc.prefSet("progUnicode", win.progUnicode)
    }
    property string pendingClear: "" // tape | notes
    function notesAnswer(line) {
        var t = line.trim()
        if (!t.length || !/[0-9]/.test(t)) return ""
        var eq = t.lastIndexOf("=")
        var src = eq > 0 ? t.substring(0, eq) : t
        var r = Calc.evaluateEx(src, win.degrees, false)
        return r.ok ? "= " + r.text : ""
    }
    function setMode(m) {
        if (m !== win.mode && !Theme.reduceMotion) modeFade.restart()
        win.mode = m
        win.menuOpen = false
        modeMenu.close()
        win.applySize(); win.savePrefs()
        if (m === "convert") convertInput.forceActiveFocus()
        else if (m === "notes") notesEdit.forceActiveFocus()
        else keyCatcher.forceActiveFocus()
    }
    function openMenu() {
        modeMenu.model = [
            { label: qsTr("Basic"), id: "basic", glyph: "＋−",
              checked: win.mode === "basic" && !win.rpn },
            { label: qsTr("Scientific"), id: "scientific", glyph: "ƒ(x)",
              checked: win.mode === "scientific" },
            { label: qsTr("Programmer"), id: "programmer", glyph: "01",
              checked: win.mode === "programmer" },
            { separator: true },
            { label: qsTr("Convert"), id: "convert", glyph: "⇄",
              checked: win.mode === "convert",
              enabled: win.mode !== "programmer" },
            { label: qsTr("RPN Mode"), id: "rpn", glyph: "⇥",
              checked: win.rpn },
            { separator: true },
            { label: qsTr("Math Notes…"), id: "notes", glyph: "✎",
              checked: win.mode === "notes" }
        ]
        win.menuOpen = true
        modeMenu.openAt(win.width - modeMenu.menuWidth - 12, 48)
    }

    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        win.setCategory("Length"); win.doConvert(false)
        // Screenshot QA hooks: --mode= --theme=dark|light --menu --tape
        // --rpn (also GLASS_DEMO_SEED). Inert in normal use.
        var args = Qt.application.arguments
        var demo = Calc.screenshotDemo()
        win.demoSeed = demo
        var wantParens = false
        for (var i = 0; i < args.length; ++i) {
            var a = String(args[i])
            if (a.indexOf("--mode=") === 0) { win.mode = a.substring(7); demo = true }
            else if (a === "--theme=light") Theme.dark = false
            else if (a === "--theme=dark") Theme.dark = true
            else if (a === "--menu") win.menuOpen = true
            else if (a === "--tape") win.showTape = true
            else if (a === "--rpn") win.rpn = true
            else if (a === "--parens") wantParens = true
        }
        if (!demo) { // restore last mode/angle/RPN/base/tape + Math Notes
            win.mode = String(Calc.prefGet("mode", "basic"))
            win.degrees = Calc.prefGet("degrees", true)
            win.rpn = Calc.prefGet("rpn", false)
            win.progBase = Calc.prefGet("progBase", 16)
            win.showBinary = Calc.prefGet("showBinary", true)
            win.showTape = Calc.prefGet("showTape", false)
            win.progUnicode = Calc.prefGet("progUnicode", false)
            if (Calc.notes.length) notesEdit.text = Calc.notes
        }
        if (demo) {
            if (win.mode === "scientific") { win.expr = "sin(30)+sqrt(144)"; win.refreshPreview() }
            else if (win.mode === "programmer") {
                win.progValue = 305419896; win.progEntry = "12345678"; win.progFresh = false
                if (wantParens) win.progStack = [{ acc: 2, op: "+" }]
            } else if (win.mode === "notes") {
