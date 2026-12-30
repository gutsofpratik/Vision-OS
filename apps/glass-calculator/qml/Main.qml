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
// tape/memory/mode in QSettings. Compact window like the reference;
// green zoom/fullscreen are live, keys scale with the window.
// Mode menu is the shared GlassContextMenu.
// Original layout code, no assets.
// mac-closer pass (original implementation): C-vs-AC entry clear,
// repeat-=, RPN in Scientific, paper-tape toggle/copy (Ctrl+T),
// thousands separators while typing + View toggle, programmer paste.
GlassWindow {
    id: win
    width: 240; height: 396; visible: true; title: qsTr("Calculator")
    // F3 batch927: per-mode minimums (incl. tape) like the fixed-size
    // mac frames -- Scientific/Convert/Notes/History can no longer
    // shrink to 240 and clip keys or drive mainArea negative.
    minimumWidth: win.baseSize().w + win.tapeW
    minimumHeight: win.baseSize().h
    color: "transparent"
    toolbarHeight: 44
    resizable: true // grow/zoom above the per-mode minimum only

    property string mode: "basic" // basic|scientific|programmer|convert|notes
    property bool rpn: false
    property bool degrees: true
    property bool second: false
    property bool showTape: false
    property bool showSeparators: true // mac View > Thousands Separators
    property string repeatOp: "" // repeat-= : last top-level op+operand
    property string repeatOperand: ""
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
    property int bitFocus: 31 // roving keyboard bit in the binary strip
    property bool progUnicode: false
    property var progStack: [] // [{acc, op}] parenthesis contexts
    property bool demoSeed: false // screenshot QA: never persist seed state
    property bool notesReady: false // gate notes persistence until restore
    property bool qaGraph: false // --graph screenshot hook: open graph sheet

    // ---- converter state ----
    property string category: "Length"
    property string fromUnit: "km"
    property string toUnit: "mi"
    property string convertResult: ""
    property string convertFormula: ""
    // Manual currency rates (Convert > Currency): the status line
    // under the rate editor, refreshed on save/clear/category.
    property string rateStatus: ""

    readonly property int tapeW: showTape ? 152 : 0
    function baseSize() {
        if (mode === "scientific") return { w: 693, h: 434 }
        if (mode === "programmer") return { w: 534, h: showBinary ? 594 : 517 }
        if (mode === "convert") return { w: 680, h: 540 }
        if (mode === "notes") return { w: 540, h: 520 }
        return { w: 240, h: 396 }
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
        Calc.prefSet("showSeparators", win.showSeparators)
        Calc.prefSet("progUnicode", win.progUnicode)
    }
    property string pendingClear: "" // tape | notes
    // Document-scope: "name = expr" assigns a variable for the
    // lines below it (backend evaluateNotes, pure preview).
    function notesAnswers(text) {
        return Calc.evaluateNotes(text, win.degrees)
    }
    // Math Notes graphs: "y = x^2" / "f(x) = ..." lines sampled by
    // the backend (segment breaks at gaps/asymptotes); the sheet
    // below only draws what it is given.
    property real graphDomain: 10 // x in [-graphDomain, graphDomain]
    property string graphReadout: ""
    property string graphSaveStatus: ""
    property bool graphExporting: false // hide focus ring in PNG
    property var graphTraceX: null // traced x (hover or arrow keys)
    // One trace path for mouse hover and keyboard arrows, so the
    // readout and the painted rule/dots never disagree.
    function updateGraphTrace(hx) {
        win.graphTraceX = hx
        var g = win.graphData()
        var parts = ["x = " + Calc.format(Math.round(hx * 1000) / 1000)]
        for (var i = 0; i < g.series.length; ++i) {
            var near = win.nearestPoint(g.series[i], hx)
            if (near) parts.push(g.series[i].label + " = "
                + Calc.format(Math.round(near.y * 1000) / 1000))
        }
        win.graphReadout = parts.join("   ·   ")
        graphCanvas.requestPaint()
    }
    // Dark-mode hues are too pale on the light graph card (cyan/green/
    // orange under 2:1 on white); light mode gets deeper variants.
    readonly property var graphColors: Theme.dark
        ? ["#0a84ff", "#ff9f0a", "#30d158", "#bf5af2", "#ff375f", "#64d2ff"]
        : ["#0060df", "#b25e00", "#1a7f37", "#8944ab", "#d70015", "#0071a4"]
    function graphData() {
        return Calc.graphNotes(notesEdit.text, win.degrees,
                               -win.graphDomain, win.graphDomain)
    }
    function saveGraphPng() {
        var path = Calc.graphExportPath()
        if (!path) {
            win.graphSaveStatus = qsTr("Could not create the Documents folder — nothing saved.")
            return
        }
        // Grab the card (graph + legend) at 2x so the PNG stays
        // crisp; the hover trace is part of the card only while
        // hovering, which a button click ends. The keyboard focus
        // ring is inside the card and does NOT end on an
        // Accessible/shortcut activation, so hide it for the grab.
        win.graphExporting = true
        graphCard.grabToImage(function(result) {
            win.graphExporting = false
            win.graphSaveStatus = result.saveToFile(path)
                ? qsTr("Saved to %1").arg(path)
                : qsTr("Could not write %1 — nothing saved.").arg(path)
        }, Qt.size(graphCard.width * 2, graphCard.height * 2))
    }
    function graphCount() {
        // Cheap existence check for the footer button: answers say
        // "Graph" exactly for graphable lines.
        var a = win.notesAnswers(notesEdit.text), n = 0
        for (var i = 0; i < a.length; ++i) if (a[i] === "Graph") ++n
        return n
    }
    function refocusKeys() { keyCatcher.forceActiveFocus() }
    // F1 batch927: mode-aware focus return (menu dismiss/trigger in
    // Convert/Math Notes must not steal typing to keyCatcher).
    function returnFocus() {
        if (win.mode === "convert") convertInput.forceActiveFocus()
        else if (win.mode === "notes") notesEdit.forceActiveFocus()
        else win.refocusKeys()
    }
    // F1: typing from any focused control reaches the mode's editor.
    function forwardKey(event) {
        if (win.mode === "convert" || win.mode === "notes") {
            if (event.text && event.text.length === 1
                    && event.key !== Qt.Key_Space
                    && !(event.modifiers & Qt.ControlModifier)) {
                var ed = win.mode === "convert" ? convertInput : notesEdit
                ed.forceActiveFocus()
                ed.insert(ed.cursorPosition, event.text)
                event.accepted = true; return true }
            if (event.key === Qt.Key_Backspace) {
                var ed2 = win.mode === "convert" ? convertInput : notesEdit
                ed2.forceActiveFocus()
                if (ed2.cursorPosition > 0)
                    ed2.remove(ed2.cursorPosition - 1, ed2.cursorPosition)
                event.accepted = true; return true }
            return false }
        return win.calcKey(event)
    }
    function validMode(m) {
        return ["basic","scientific","programmer","convert","notes"]
            .indexOf(m) >= 0 ? m : "basic"
    }
    function setMode(m) {
        m = win.validMode(m)
        // F6: one gate for menu + Ctrl+1..4 + keyCatcher. Convert is
        // disabled from Programmer in the menu; shortcuts obey too.
        if (m === "convert" && win.mode === "programmer") {
            win.returnFocus(); return }
        // RPN has no Programmer stack UI here (f-0316 stack ops not
        // invented); entering Programmer clears it coherently.
        if (m === "programmer") win.rpn = false
        if (m !== win.mode && !Theme.reduceMotion) modeFade.restart()
        win.mode = m
        win.menuOpen = false
        modeMenu.close()
        win.applySize(); win.savePrefs()
        win.returnFocus()
    }
    function openMenu() {
        modeMenu.model = [
            { label: qsTr("Basic"), id: "basic", glyph: "+−",
              checked: win.mode === "basic" && !win.rpn },
            { label: qsTr("Scientific"), id: "scientific", glyph: "f(x)",
              checked: win.mode === "scientific" },
            { label: qsTr("Programmer"), id: "programmer", glyph: "01",
              checked: win.mode === "programmer" },
            { separator: true },
            { label: qsTr("Convert"), id: "convert", glyph: "⇄",
              checked: win.mode === "convert",
              enabled: win.mode !== "programmer" },
            { label: qsTr("RPN Mode"), id: "rpn", glyph: "⇥",
              checked: win.rpn, enabled: win.mode !== "programmer" },
            { separator: true },
            { label: qsTr("Math Notes…"), id: "notes", glyph: "✎",
              checked: win.mode === "notes" },
            { separator: true },
            { label: win.showTape ? qsTr("Hide History") : qsTr("Show History"),
              id: "tape", glyph: "☰", checked: win.showTape },
            { label: qsTr("Thousands Separators"), id: "separators",
              glyph: "1,000", checked: win.showSeparators }
        ]
        win.menuOpen = true
        modeMenu.openAt(win.width - modeMenu.menuWidth - 12, 48)
    }

    Component.onCompleted: {
        // Follows system appearance like every other app (light
        // key/display palette below); dark video frame is the
        // dark-mode face, not a pin.
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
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
            if (a.indexOf("--mode=") === 0) { win.mode = win.validMode(a.substring(7)); demo = true }
            else if (a === "--theme=light") Theme.dark = false
            else if (a === "--theme=dark") Theme.dark = true
            else if (a === "--menu") win.menuOpen = true
            else if (a === "--tape") win.showTape = true
            else if (a === "--rpn") win.rpn = true
            else if (a === "--parens") wantParens = true
            else if (a === "--graph") win.qaGraph = true
        }
        if (!demo) { // restore last mode/angle/RPN/base/tape + Math Notes
            win.mode = win.validMode(String(Calc.prefGet("mode", "basic")))
            win.degrees = Calc.prefGet("degrees", true)
            win.rpn = Calc.prefGet("rpn", false)
            win.progBase = Calc.prefGet("progBase", 16)
            if ([8, 10, 16].indexOf(win.progBase) < 0) win.progBase = 16
            if (win.mode === "programmer") win.rpn = false
            win.showBinary = Calc.prefGet("showBinary", true)
            win.showTape = Calc.prefGet("showTape", false)
            win.showSeparators = Calc.prefGet("showSeparators", true)
            win.progUnicode = Calc.prefGet("progUnicode", false)
            if (Calc.notes.length) notesEdit.text = Calc.notes
        }
        if (demo) {
            if (win.mode === "scientific") { win.expr = "sin(30)+sqrt(144)"; win.refreshPreview() }
            else if (win.mode === "programmer") {
                win.progValue = 305419896; win.progEntry = "12345678"; win.progFresh = false
                if (wantParens) win.progStack = [{ acc: 2, op: "+" }]
            } else if (win.mode === "notes") {
                notesEdit.text = "Rent share\n12400 / 4\nGroceries\n2380 + 1450 + 620\n15% of salary\n85000 × 15%\nsqrt(2) × 100\ny = x^2 / 10 - 3"
            } else if (win.rpn) {
                win.rpnStack = [128, 46]; win.rpnEntry = ""
            } else if (win.mode === "basic") {
                win.expr = "128×46"; win.refreshPreview()
            }
        }
        win.notesReady = true
        if (win.qaGraph) { graphSheet.open(); graphCanvas.requestPaint() }
        win.applySize()
        if (win.menuOpen) win.openMenu()
        win.returnFocus()
    }

    // ================= converter =================
    function setCategory(c) {
        win.category = c
        var u = Calc.units(c)
        win.fromUnit = u.length > 3 ? u[3] : u[0]
        win.toUnit = u.length > 1 ? u[1] : u[0]
        if (c === "Length") { win.fromUnit = "km"; win.toUnit = "mi" }
        if (c === "Temperature") { win.fromUnit = "°C"; win.toUnit = "°F" }
        if (c === "Mass") { win.fromUnit = "kg"; win.toUnit = "lb" }
        if (c === "Data") { win.fromUnit = "GB"; win.toUnit = "GiB" }
        if (c === "Currency") { win.fromUnit = "USD"; win.toUnit = "INR"
                                win.refreshRates() }
        win.doConvert(false)
    }
    function refreshRates() {
        var r = Calc.currencyRates()
        var parts = []
        var codes = Calc.currencyCodes()
        for (var i = 0; i < codes.length; ++i)
            if (r[codes[i]] !== undefined)
                parts.push("1 USD = " + Calc.format(r[codes[i]])
                           + " " + codes[i])
        win.rateStatus = parts.length === 0
            ? qsTr("No manual rates saved — currency conversion stays off until you save one. Rates are never fetched.")
            : qsTr("Saved: %1 (changed %2). Your rates only — never fetched.")
                  .arg(parts.join(" · ")).arg(Calc.currencyRatesUpdated())
    }
    // F8 batch927: strict numeric input -- "1abc"/"1.2.3"/"1,2,3"/
    // "0x10" must not silently misparse into a copyable result.
    // Thousands commas only in proper groups.
    function parseStrictNumber(t) {
        var x = String(t).trim()
        if (!/^[+-]?(\d{1,3}(,\d{3})+|\d+)(\.\d*)?([eE][+-]?\d+)?$/.test(x)
                && !/^[+-]?\.\d+([eE][+-]?\d+)?$/.test(x)) return NaN
        return parseFloat(x.replace(/,/g, ""))
    }
    function doConvert(record) {
        var v = win.parseStrictNumber(convertInput.text)
        if (isNaN(v)) { win.convertResult = "—"
            win.convertFormula = String(convertInput.text).trim().length
                ? qsTr("Enter a valid number to convert.")
                : qsTr("Type a number to convert."); return }
        var r = Calc.convertEx(v, win.category, win.fromUnit, win.toUnit, record)
        if (r.ok) { win.convertResult = Calc.format(r.value); win.convertFormula = r.formula }
        else { win.convertResult = "—"; win.convertFormula = r.error }
    }

    // ================= calculator core =================
    function refreshPreview() {
        if (win.expr.trim().length === 0) { win.previewText = ""; return }
        var r = Calc.evaluateEx(win.expr, win.degrees, false)
        win.previewText = r.ok ? "= " + r.text : ""
        if (!win.justEvaluated) win.errorText = ""
    }
    function insertText(t, freshStart) {
        if (win.justEvaluated) {
            if (freshStart) { win.repeatOp = ""; win.repeatOperand = "" }
            win.expr = freshStart ? t : win.lastRaw + t
            win.justEvaluated = false
        } else win.expr += t
        win.refreshPreview()
    }
    function currentValue() {
        var r = Calc.evaluateEx(win.expr, win.degrees, false)
        return r.ok ? r.value : parseFloat(win.lastRaw)
    }
    // Thousands separators while typing (mac): group the integer
    // part of each number in the shown expression/entry; the stored
    // expression stays plain so the parser never sees commas.
    function groupDigits(intPart) {
        return intPart.replace(/\B(?=(\d{3})+(?!\d))/g, ",")
    }
    function groupedExpr(e) {
        if (!win.showSeparators) return e
        return e.replace(/(^|[^\d.eE])(\d{4,})(\.\d*)?/g,
            function(m, pre, intPart, frac) {
                return pre + win.groupDigits(intPart) + (frac || "") })
    }
    function groupedEntry(e) { // single typed number, maybe signed
        if (!win.showSeparators) return e
        var m = e.match(/^(-?)(\d+)(\.\d*)?$/)
        return m ? m[1] + win.groupDigits(m[2]) + (m[3] || "") : e
    }
    function sep(t) { // honour the separators toggle on formatted text
        return win.showSeparators ? t : String(t).replace(/,/g, "")
    }
    function toggleTape() { // mac Show/Hide Paper Tape (Ctrl+T)
        win.showTape = !win.showTape; win.applySize(); win.savePrefs()
    }
    function copyTape() { // paper tape as text, oldest first
        var lines = []
        for (var i = Calc.tapeEntries.length - 1; i >= 0; --i)
            lines.push(Calc.tapeEntries[i].expr + " = "
                       + Calc.tapeEntries[i].result)
        if (lines.length) Calc.copyText(lines.join("\n"))
    }
    // F10 tape roving helpers (tapeList defined in sidebar below).
    function moveTapeFocus(delta) {
        if (!Calc.tapeEntries.length) return
        tapeList.currentIndex = Math.max(0, Math.min(
            Calc.tapeEntries.length - 1, tapeList.currentIndex + delta))
        var it = tapeList.itemAtIndex(tapeList.currentIndex)
        if (it) it.forceActiveFocus()
    }
    function deleteTapeRow(idx) {
        Calc.removeTape(idx)
        Qt.callLater(function() { // focus neighbour, never nowhere
            if (!Calc.tapeEntries.length) { win.returnFocus(); return }
            tapeList.currentIndex = Math.min(idx, Calc.tapeEntries.length - 1)
            var it = tapeList.itemAtIndex(tapeList.currentIndex)
            if (it) it.forceActiveFocus(); else win.returnFocus() })
    }
    function progBaseSubscript() { // f-0320: 0₁₆ base subscript
        return win.progBase === 16 ? "\u2081\u2086"
             : win.progBase === 10 ? "\u2081\u2080" : "\u2088"
    }
    function copyDisplay() { // copy plain value, no subscript glyphs
        Calc.copyText(win.mode === "programmer"
            ? win.sep(win.progDisplay()) : win.displayMain())
    }
    function displayMain() {
        if (win.mode === "programmer")
            return win.sep(win.progDisplay()) + win.progBaseSubscript()
        if (win.rpn && (win.mode === "basic" || win.mode === "scientific"))
            return win.rpnEntry.length ? win.groupedEntry(win.rpnEntry)
                : (win.rpnStack.length ? win.sep(Calc.format(win.rpnStack[win.rpnStack.length - 1])) : "0")
        return win.sep(win.justEvaluated || win.expr.length === 0 ? win.resultText
            : (win.previewText.length > 2 ? win.previewText.substring(2)
                                           : (win.groupedExpr(win.expr) || "0")))
    }
    function displaySub() {
        if (win.mode === "programmer") {
            var ch = win.progChar()
            return qsTr("Decimal %1").arg(win.sep(Calc.format(win.progValue)))
                + (ch.length ? "   ·   " + (win.progUnicode ? qsTr("Unicode ") : qsTr("ASCII ")) + ch : "")
                + (win.progStack.length
                   ? "   ·   " + "(".repeat(win.progStack.length) : "")
                + (win.progPending.length ? "   " + win.progPending : "")
        }
        if (win.rpn && (win.mode === "basic" || win.mode === "scientific"))
            return win.rpnStack.length
                ? win.rpnStack.map(function(v) { return win.sep(Calc.format(v)) }).join("  ·  ")
                : qsTr("RPN — type a number, press =")
        if (Calc.hasMemory)
            return qsTr("M  %1").arg(win.sep(Calc.format(Calc.memory)))
                   + (win.expr.length ? "   ·   " + win.groupedExpr(win.expr) : "")
        return win.groupedExpr(win.expr)
    }

    // ---- RPN ----
    function rpnPress(act) {
        var ops = ["+", "-", "×", "÷", "^", "%", "root"]
        if (/^[0-9.]$/.test(act)) {
            if (act === "." && win.rpnEntry.indexOf(".") >= 0) return
            win.rpnEntry += act; win.errorText = ""; return
        }
        if (act === "ac") { // C clears the entry; AC (no entry) the stack
            if (win.rpnEntry.length) win.rpnEntry = ""
            else win.rpnStack = []
            win.errorText = ""; return }
        if (act === "angle") { win.degrees = !win.degrees; win.savePrefs(); return }
        if (act === "second") { win.second = !win.second; return }
        if (act === "mc") { Calc.memoryClear(); return }
        if (act === "mr" || act === "rand" || act === "π" || act === "e") {
            if (win.rpnEntry.length) win.rpnPress("enter")
            win.rpnStack = win.rpnStack.concat([act === "mr" ? Calc.memory
                : act === "rand" ? Math.random() : act === "π" ? Math.PI : Math.E])
            return }
        if (act === "ms" || act === "m+" || act === "m-") {
            var mv = win.rpnEntry.length ? parseFloat(win.rpnEntry)
                : win.rpnStack.length ? win.rpnStack[win.rpnStack.length - 1] : 0
            var memOk = act === "ms" ? Calc.memoryStore(mv)
                : act === "m+" ? Calc.memoryAdd(mv)
                : Calc.memorySubtract(mv)
            win.errorText = memOk ? "" : Calc.error
            return }
        if (act === "(" || act === ")" || act === "×10^(") return // no parens in RPN
        if (/^(asin|acos|atan|asinh|acosh|atanh|sin|cos|tan|sinh|cosh|tanh|sqrt|cbrt|log|ln|exp)\($/.test(act)
                || ["^2", "^3", "!", "inv", "10^("].indexOf(act) >= 0) {
            // Scientific unary keys act on the entry, else stack top.
            var fromEntry = win.rpnEntry.length > 0
            if (!fromEntry && !win.rpnStack.length) return
            var uv = fromEntry ? parseFloat(win.rpnEntry)
                               : win.rpnStack[win.rpnStack.length - 1]
            var uexpr = act === "inv" ? "1/(" + uv + ")"
                : act === "10^(" ? "10^(" + uv + ")"
                : act.charAt(act.length - 1) === "(" ? act + uv + ")"
                : "(" + uv + ")" + act
            var ur = Calc.evaluateEx(uexpr, win.degrees, false)
            if (!ur.ok) { win.errorText = ur.error; return }
            if (fromEntry) win.rpnEntry = String(ur.value)
            else { var us = win.rpnStack.slice()
                   us[us.length - 1] = ur.value; win.rpnStack = us }
            win.errorText = ""; return }
        if (act === "^(1/") act = "root" // ʸ√x: a^(1/b), binary like xʸ
        if (act === "back") { win.rpnEntry = win.rpnEntry.substring(0, win.rpnEntry.length - 1); return }
        if (act === "neg") {
            if (win.rpnEntry.length)
                win.rpnEntry = win.rpnEntry.startsWith("-") ? win.rpnEntry.substring(1) : "-" + win.rpnEntry
            else if (win.rpnStack.length) {
                var s = win.rpnStack.slice(); s[s.length - 1] = -s[s.length - 1]; win.rpnStack = s
            }
            return
        }
        if (act === "enter" || act === "eq") {
            if (win.rpnEntry.length) {
                var v = parseFloat(win.rpnEntry)
                if (!isNaN(v)) win.rpnStack = win.rpnStack.concat([v])
                win.rpnEntry = ""
            } else if (win.rpnStack.length)
                win.rpnStack = win.rpnStack.concat([win.rpnStack[win.rpnStack.length - 1]])
            return
        }
        if (ops.indexOf(act) >= 0) {
            if (win.rpnEntry.length) { win.rpnPress("enter") }
            if (win.rpnStack.length < 2) { win.errorText = qsTr("RPN needs two numbers on the stack"); return }
            var st = win.rpnStack.slice()
            var b = st.pop(), a = st.pop(), r = 0
            if (act === "+") r = a + b
            else if (act === "-") r = a - b
            else if (act === "×") r = a * b
            else if (act === "÷") { if (b === 0) { win.errorText = qsTr("division by zero"); return } r = a / b }
            else if (act === "^") r = Math.pow(a, b)
            else if (act === "root") r = Math.pow(a, 1 / b)
            else if (act === "%") r = a * b / 100
            st.push(r); win.rpnStack = st; win.errorText = ""
            return
        }
    }

    function press(act) {
        if (win.mode === "programmer") { win.progPress(act); return }
        if (win.rpn && (win.mode === "basic" || win.mode === "scientific")) { win.rpnPress(act); return }
        if (act === "ac") {
            // mac C vs AC: C clears only the current entry (the
            // trailing number), keeping "5 +" alive; with no entry
            // to clear (or right after "=") it is AC, clearing all.
            if (!win.justEvaluated && /[0-9.]$/.test(win.expr)) {
                win.expr = win.expr.replace(/[0-9.]+$/, "")
                if (win.expr.length === 0) win.resultText = "0"
                win.errorText = ""; win.refreshPreview(); return
            }
            win.expr = ""; win.resultText = "0"; win.lastRaw = "0"
            win.previewText = ""; win.errorText = ""; win.justEvaluated = false
            win.pendingOp = ""; win.repeatOp = ""; win.repeatOperand = ""
            return
        }
        if (act === "back") {
            if (win.justEvaluated) { win.expr = ""; win.justEvaluated = false }
            else {
                // Delete a whole function token, not just its bracket.
                var m = win.expr.match(/(asin|acos|atan|asinh|acosh|atanh|sin|cos|tan|sinh|cosh|tanh|sqrt|cbrt|log|ln|exp)\($/)
                win.expr = m ? win.expr.substring(0, win.expr.length - m[0].length)
                             : win.expr.substring(0, win.expr.length - 1)
            }
            win.refreshPreview(); return
        }
        if (act === "eq") {
            // mac repeat-=: "=" again re-applies the last operation
            // (5 + 3 = = → 11) and tapes each repeat.
            if (win.justEvaluated && win.repeatOp.length) {
                var rexpr = win.lastRaw + win.repeatOp + win.repeatOperand
                var rr = Calc.evaluateEx(rexpr, win.degrees, true)
                if (rr.ok) { win.expr = rexpr; win.resultText = rr.text
                             win.lastRaw = String(rr.value); win.errorText = "" }
                else win.errorText = rr.error
                return
            }
            if (win.expr.trim().length === 0) return
            // "=" auto-closes open brackets: sin(30  ->  sin(30)
            var open = (win.expr.match(/\(/g) || []).length
                     - (win.expr.match(/\)/g) || []).length
            if (open > 0) win.expr += ")".repeat(open)
            var r = Calc.evaluateEx(win.expr, win.degrees, true)
            if (r.ok) {
                // Remember the last top-level binary op for repeat-=.
                win.repeatOp = ""; win.repeatOperand = ""
                var depth = 0
                for (var i = win.expr.length - 1; i > 0; --i) {
                    var ch = win.expr.charAt(i)
                    if (ch === ")") ++depth
                    else if (ch === "(") --depth
                    else if (depth === 0 && "+-×÷^".indexOf(ch) >= 0
                             && "0123456789.)%!πe".indexOf(win.expr.charAt(i - 1)) >= 0
                             && !(win.expr.charAt(i - 1) === "e" && i > 1
                                  && /[0-9.]/.test(win.expr.charAt(i - 2)))) {
                        win.repeatOp = ch
                        win.repeatOperand = win.expr.substring(i + 1)
                        break
                    }
                }
                win.resultText = r.text; win.lastRaw = String(r.value)
                win.previewText = ""; win.errorText = ""; win.justEvaluated = true
                win.pendingOp = ""
            } else win.errorText = r.error
            return
        }
        if (act === "neg") {
            var e = win.justEvaluated ? win.lastRaw : win.expr
            if (e.length === 0) return
            win.expr = e.startsWith("-(") && e.endsWith(")")
                ? e.substring(2, e.length - 1) : "-(" + e + ")"
            win.justEvaluated = false; win.refreshPreview(); return
        }
        if (act === "inv") {
            var v1 = win.justEvaluated ? win.lastRaw : win.expr
            if (v1.length) { win.expr = "1/(" + v1 + ")"; win.justEvaluated = false; win.refreshPreview() }
            return
        }
        if (act === "angle") { win.degrees = !win.degrees
                               win.refreshPreview(); win.savePrefs(); return }
        if (act === "second") { win.second = !win.second; return }
        if (act === "mc") { Calc.memoryClear(); return }
        if (act === "mr") { win.insertText("(" + String(Calc.memory) + ")", true); return }
        if (act === "ms" || act === "m+" || act === "m-") {
            var cv = win.currentValue()
            var okMem = act === "ms" ? Calc.memoryStore(cv)
                : act === "m+" ? Calc.memoryAdd(cv)
                : Calc.memorySubtract(cv)
            win.errorText = okMem ? "" : Calc.error
            return }
        if (act === "rand") { win.insertText(String(Math.random().toFixed(6)), true); return }
        // Postfix / binary sci keys act on the current value: after "="
        // they continue from the result (x² squares it), never start a
        // fresh expression beginning "^2". With nothing typed, inert.
        if (["^2", "^3", "^(1/", "×10^(", ")"].indexOf(act) >= 0) {
            if (!win.justEvaluated && win.expr.trim().length === 0) return
            win.insertText(act, false); return
        }
        var isOperator = ["+", "-", "×", "÷", "^", "%", "!"].indexOf(act) >= 0
        // Pressing a second operator replaces the trailing one (mac
        // behaviour) instead of building "5++" the parser must reject.
        if (["+", "-", "×", "÷"].indexOf(act) >= 0 && !win.justEvaluated
                && win.expr.length > 1
                && ["+", "-", "×", "÷"].indexOf(win.expr.slice(-1)) >= 0) {
            win.expr = win.expr.slice(0, -1) + act
            win.pendingOp = act; win.refreshPreview(); return
        }
        // One decimal point per number segment.
        if (act === ".") {
            var seg = win.expr.split(/[+\-×÷(^]/).pop()
            if (seg.indexOf(".") >= 0) return
        }
        win.pendingOp = isOperator ? act : win.pendingOp
        if (/^[0-9.]$/.test(act)) win.pendingOp = ""
        win.insertText(act, !isOperator)
    }

    // ================= programmer =================
    function progDisplay() {
        if (win.progEntry.length) return win.progBase === 10
            ? win.groupedEntry(win.progEntry) : win.progEntry
        var v = win.progValue
        if (win.progBase === 10) return Calc.format(v)
        return (v >>> 0).toString(win.progBase).toUpperCase()
    }
    function progChar() {
        var v = win.progValue
        if (win.progUnicode) return v > 31 && v < 0x110000 ? String.fromCodePoint(v) : ""
        return v > 31 && v < 127 ? String.fromCharCode(v) : ""
    }
    function progSetFromEntry() {
        if (!win.progEntry.length) return
        var neg = win.progEntry.startsWith("-")
        var digits = neg ? win.progEntry.substring(1) : win.progEntry
        var v = parseInt(digits || "0", win.progBase)
        win.progValue = (neg ? -v : v) | 0
    }
    function progApply(op, a, b) {
        if (op === "+") return (a + b) | 0
        if (op === "-") return (a - b) | 0
        if (op === "×") return Math.imul(a, b)
        if (op === "÷") { if (b === 0) { win.errorText = qsTr("division by zero"); return a } return (a / b) | 0 }
        if (op === "AND") return a & b
        if (op === "OR") return a | b
        if (op === "XOR") return a ^ b
        if (op === "NOR") return ~(a | b)
        if (op === "mod") { if (b === 0) { win.errorText = qsTr("division by zero"); return a } return a % b }
        if (op === "X<<Y" || op === "X>>Y") {
            // F7: shift-by-32 silently shifted 0 via &31; refuse loudly.
            if (b < 0 || b > 31) { win.errorText = qsTr("shift count out of range (0–31)"); return a }
            return op === "X<<Y" ? a << b : a >> b }
        return b
    }
    function progCommit() {
        win.progSetFromEntry()
        if (win.progPending.length) {
            win.progValue = win.progApply(win.progPending, win.progAcc, win.progValue)
            win.progPending = ""
        }
        win.progEntry = ""; win.progFresh = true
    }
    function progPress(act) {
        var binOps = ["+", "-", "×", "÷", "AND", "OR", "XOR", "NOR", "X<<Y", "X>>Y", "mod"]
        if (/^[0-9A-F]$/.test(act)) {
            if (parseInt(act, 16) >= win.progBase) return
            if (win.progFresh) { win.progEntry = ""; win.progFresh = false }
            // Cap at 32-bit width for the base (8 hex / 10 dec / 11 oct)
            // so the entry can never disagree with the wrapped value.
            var maxDigits = win.progBase === 16 ? 8 : win.progBase === 10 ? 10 : 11
            if (win.progEntry.replace("-", "").length < maxDigits) win.progEntry += act
            win.errorText = ""; win.progSetFromEntry(); return
        }
        if (act === "ac") {
            // C clears the entry only (pending op/stack survive);
            // AC with no entry clears everything.
            if (win.progEntry.length) {
                win.progEntry = ""; win.progValue = 0
                win.progFresh = true; win.errorText = ""; return
            }
            win.progValue = 0; win.progEntry = ""; win.progPending = ""
            win.progAcc = 0; win.progFresh = true; win.errorText = ""
            win.progStack = []; return
        }
        if (act === "back") {
            win.progEntry = win.progEntry.substring(0, win.progEntry.length - 1)
            if (win.progEntry.length && win.progEntry !== "-") win.progSetFromEntry()
            else win.progValue = 0
            return
        }
        if (act === "ff" || act === "00") {
            if (act === "ff" && win.progBase !== 16) return
            if (win.progFresh) { win.progEntry = ""; win.progFresh = false }
            var maxD = win.progBase === 16 ? 8 : win.progBase === 10 ? 10 : 11
            var add = act === "ff" ? "FF" : "00"
            if (win.progEntry.replace("-", "").length + 2 <= maxD)
                win.progEntry += add
            win.progSetFromEntry(); return
        }
        if (act === "flip8" || act === "flip16") {
            win.progSetFromEntry()
            var u = win.progValue >>> 0
            win.progValue = (act === "flip8"
                ? (((u & 0xff) << 24) | ((u & 0xff00) << 8)
                   | ((u >>> 8) & 0xff00) | (u >>> 24))
                : (((u & 0xffff) << 16) | (u >>> 16))) | 0
            win.progEntry = ""; win.progFresh = true; return
        }
        if (act === "neg" || act === "NEG") {
            win.progSetFromEntry(); win.progValue = (-win.progValue) | 0
            win.progEntry = ""; win.progFresh = true; return
        }
        if (act === "NOT") {
            win.progSetFromEntry(); win.progValue = ~win.progValue
            win.progEntry = ""; win.progFresh = true; return
        }
        if (act === "<<" || act === ">>" || act === "RoL" || act === "RoR") {
            var hadEntry = win.progEntry.length > 0
            win.progSetFromEntry()
            var n = 1
            // A typed count shifts by that count when an operator is
            // pending is ambiguous; mac shifts by one per press, so do
            // exactly that and keep the entry as the value.
            void hadEntry
            if (act === "<<") win.progValue = win.progValue << n
            else if (act === ">>") win.progValue = win.progValue >> n
            else if (act === "RoL") win.progValue = (win.progValue << n) | (win.progValue >>> (32 - n))
            else win.progValue = (win.progValue >>> n) | (win.progValue << (32 - n))
            win.progValue = win.progValue | 0
            win.progEntry = ""; win.progFresh = true; return
        }
        if (binOps.indexOf(act) >= 0) {
            win.progCommit()
            win.progAcc = win.progValue; win.progPending = act
            win.progFresh = true; return
        }
        if (act === "(") {
            // Push the outer context; a typed value with no pending
            // operator multiplies implicitly: 2(3+4) = 14. A typed
            // operand WITH a pending operator commits first, so
            // 2+3(4) keeps the 3: (2+3)×4, not 2+(4).
            if (win.progPending.length && win.progEntry.length) {
                win.progCommit()
                win.progStack = win.progStack.concat(
                    [{ acc: win.progValue, op: "×" }])
            } else if (win.progPending.length)
                win.progStack = win.progStack.concat(
                    [{ acc: win.progAcc, op: win.progPending }])
            else if (win.progEntry.length || win.progValue !== 0) {
                win.progSetFromEntry()
                win.progStack = win.progStack.concat(
                    [{ acc: win.progValue, op: "×" }])
            } else
                win.progStack = win.progStack.concat([{ acc: 0, op: "" }])
            win.progValue = 0; win.progEntry = ""; win.progPending = ""
            win.progAcc = 0; win.progFresh = true; return
        }
        if (act === ")") {
            if (!win.progStack.length) return
            win.progCommit()
            var st = win.progStack.slice(); var ctx = st.pop()
            win.progStack = st
            if (ctx.op.length)
                win.progValue = win.progApply(ctx.op, ctx.acc, win.progValue)
            win.progEntry = ""; win.progFresh = true; return
        }
        if (act === "eq") {
            win.progCommit()
            while (win.progStack.length) { // "=" auto-closes open parens
                var st2 = win.progStack.slice(); var ctx2 = st2.pop()
                win.progStack = st2
                if (ctx2.op.length)
                    win.progValue = win.progApply(ctx2.op, ctx2.acc,
                                                  win.progValue)
            }
            win.progEntry = ""; win.progFresh = true; return
        }
    }
    function progSetBase(b) {
        win.progSetFromEntry()
        win.progBase = b; win.progEntry = ""; win.progFresh = true
        win.savePrefs()
    }
    function progToggleBit(bit) {
        win.progValue = (win.progValue ^ (1 << bit)) | 0
        // Editing the displayed left operand while an operator is
        // pending must move the accumulator too, or "=" discards it.
        if (win.progPending.length && !win.progEntry.length)
            win.progAcc = win.progValue
        win.progEntry = ""; win.progFresh = true
    }

    // ================= keypad models =================
    function k(label, act, kind) { return { l: label, a: act || label, k: kind || "digit" } }
    function basicRows() {
        // "=" label in every mode (Pratik Dec 26: "enter should
        // be ="); RPN action stays "enter" (push), Enter/= keys
        // both trigger it (keyboard handler below).
        var eq = win.rpn ? k("=", "enter", "eq") : k("=", "eq", "eq")
        return [
            [k("", "back", "func"), k((win.rpn ? win.rpnEntry.length : win.expr.length && !win.justEvaluated) ? "C" : "AC", "ac", "func"),
             k("%", "%", "func"), k("÷", "÷", "op")],
            [k("7"), k("8"), k("9"), k("×", "×", "op")],
            [k("4"), k("5"), k("6"), k("−", "-", "op")],
            [k("1"), k("2"), k("3"), k("+", "+", "op")],
            [k("±", "neg", "digit"), k("0"), k("."), eq]
        ]
    }
    function sciRows() {
        var s = win.second
        return [
            [k("(", "(", "sci"), k(")", ")", "sci"), k("mc", "mc", "sci"),
             k("m+", "m+", "sci"), k("m−", "m-", "sci"), k("mr", "mr", "sci"),
             k("", "back", "func"),
             k((win.rpn ? win.rpnEntry.length : win.expr.length && !win.justEvaluated) ? "C" : "AC", "ac", "func"),
             k("%", "%", "func"), k("÷", "÷", "op")],
            [k("2nd", "second", "sci"), k("x²", "^2", "sci"), k("x³", "^3", "sci"),
             k("xʸ", "^", "sci"), k("eˣ", "exp(", "sci"), k("10ˣ", "10^(", "sci"),
             k("7"), k("8"), k("9"), k("×", "×", "op")],
            [k("1/x", "inv", "sci"), k("²√x", "sqrt(", "sci"), k("³√x", "cbrt(", "sci"),
             k("ʸ√x", "^(1/", "sci"), k("ln", "ln(", "sci"), k("log₁₀", "log(", "sci"),
             k("4"), k("5"), k("6"), k("−", "-", "op")],
            [k("x!", "!", "sci"),
             k(s ? "sin⁻¹" : "sin", s ? "asin(" : "sin(", "sci"),
             k(s ? "cos⁻¹" : "cos", s ? "acos(" : "cos(", "sci"),
             k(s ? "tan⁻¹" : "tan", s ? "atan(" : "tan(", "sci"),
             k("e", "e", "sci"), k("EE", "×10^(", "sci"),
             k("1"), k("2"), k("3"), k("+", "+", "op")],
            [k("Rand", "rand", "sci"),
             k(s ? "sinh⁻¹" : "sinh", s ? "asinh(" : "sinh(", "sci"),
             k(s ? "cosh⁻¹" : "cosh", s ? "acosh(" : "cosh(", "sci"),
             k(s ? "tanh⁻¹" : "tanh", s ? "atanh(" : "tanh(", "sci"),
             k("π", "π", "sci"), k(win.degrees ? "Rad" : "Deg", "angle", "sci"),
             k("±", "neg", "digit"), k("0"), k("."),
             win.rpn ? k("=", "enter", "eq") : k("=", "eq", "eq")]
        ]
    }
    function progRows() {
        return [
            [k("", "back", "func"), k("(", "(", "sci"), k(")", ")", "sci"),
             k("D", "D", "sci"), k("E", "E", "sci"), k("F", "F", "sci"),
             k(win.progEntry.length ? "C" : "AC", "ac", "func")],
            [k("AND", "AND", "sci"), k("OR", "OR", "sci"), k("XOR", "XOR", "sci"),
             k("A", "A", "sci"), k("B", "B", "sci"), k("C", "C", "sci"),
             k("÷", "÷", "op")],
            [k("NOR", "NOR", "sci"), k("<<", "<<", "sci"), k(">>", ">>", "sci"),
             k("7"), k("8"), k("9"), k("×", "×", "op")],
            [k("NOT", "NOT", "sci"), k("X<<Y", "X<<Y", "sci"), k("X>>Y", "X>>Y", "sci"),
             k("4"), k("5"), k("6"), k("−", "-", "op")],
            [k("NEG", "NEG", "sci"), k("RoL", "RoL", "sci"), k("RoR", "RoR", "sci"),
             k("1"), k("2"), k("3"), k("+", "+", "op")],
            [k("mod", "mod", "sci"), k("flip\u2088", "flip8", "sci"),
             k("flip\u2081\u2086", "flip16", "sci"), k("FF", "ff", "digit"),
             k("0"), k("00", "00", "digit"), k("=", "eq", "eq")]
        ]
    }

    // ================= components =================
    // Circular (basic) / oval (scientific, programmer) key.
    // func = light grey, black glyph · digit = dark grey, white glyph ·
    // sci = darker grey · op/eq = orange. Light appearance mirrors it.
    component Key: Rectangle {
        id: key
        property string label: ""
        property string act: ""
        property string kind: "digit"
        property real keyW: 51
        property real keyH: 51
        property bool active: false
        property bool keyEnabled: true
        signal tapped(string act)
        width: key.keyW; height: key.keyH
        radius: key.keyH / 2
        // A digit outside the programmer base is disabled, not just
        // greyed: Item.enabled is what AT reports as the disabled
        // state (keyEnabled alone was invisible to it, so the key
        // still presented as a live pressable button).
        enabled: key.keyEnabled
        readonly property color fg: !key.keyEnabled ? Theme.disabledText
            : key.active && (key.kind === "op" || key.kind === "eq")
            ? "#b25e00"
            : key.kind === "func" ? "#111113"
            : (key.kind === "op" || key.kind === "eq") ? "white"
            : Theme.dark ? "white" : "#1c1c20"
        color: !key.keyEnabled ? Theme.disabledFill
             : key.active && (key.kind === "op" || key.kind === "eq") ? "white"
             : key.active ? (Theme.dark ? "#f5f5f7" : "#1c1c20")
             : key.kind === "op" || key.kind === "eq"
               ? (Theme.increaseContrast ? "#b25e00" : "#ff9f0a")
             : key.kind === "func" ? (Theme.dark ? "#a5a5a8" : "#b8b8bf")
             : key.kind === "sci" ? (Theme.dark ? "#2c2c2f" : "#cfcfd6")
             : (Theme.dark ? "#333336" : "#e2e2e8")
        border.color: Theme.increaseContrast ? Theme.hairline
            : Theme.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.08)
        border.width: 1
        scale: keyArea.pressed && key.keyEnabled && !Theme.reduceMotion
               ? Theme.pressScale : 1
        Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.pressMs } }
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Rectangle { anchors.fill: parent; anchors.margins: 1
                    radius: Math.max(0, parent.radius - 1)
                    color: Theme.dark ? "white" : "black"
                    opacity: keyArea.containsMouse && !keyArea.pressed && key.keyEnabled
                             ? (Theme.dark ? 0.10 : 0.06) : 0
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.hoverMs } } }
        Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: key.label
               visible: key.act !== "back"
               color: key.active && key.kind === "sci"
                   ? (Theme.dark ? "#111113" : "white") : key.fg
               font.family: Theme.font
               font.pixelSize: key.label.length >= 4 ? 13
                   : key.label.length === 3 ? 15
                   : key.label.length === 2 ? 17
                   : key.keyH >= 50 ? 24 : 20
               font.weight: Font.Medium }
        GlassIcon { id: backIcon; anchors.centerIn: parent
                    name: "backspace"
                    width: 26; height: 26; color: key.fg
                    visible: key.act === "back" && backIcon.known }
        Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: "\u232b"
               visible: key.act === "back" && !backIcon.known
               color: key.fg; font.family: Theme.font
               font.pixelSize: 22; font.weight: Font.Medium }
        MouseArea { id: keyArea; anchors.fill: parent; hoverEnabled: true
                    enabled: key.keyEnabled
                    onClicked: key.tapped(key.act) }
        Keys.onPressed: function(event) { win.forwardKey(event) }
        Accessible.role: Accessible.Button
        Accessible.name: key.act === "back" ? qsTr("Delete")
            : key.act === "eq" ? qsTr("Equals")
            : key.act === "ac" ? qsTr("All clear")
            : key.act === "neg" ? qsTr("Plus or minus")
            : key.act === "enter" ? qsTr("Equals") : key.label
        Accessible.description: key.keyEnabled ? ""
            : qsTr("Not available in this base")
        Accessible.focusable: key.keyEnabled
        Accessible.onPressAction: if (key.keyEnabled) key.tapped(key.act)
    }

    component UnitRow: Rectangle {
        id: unitRow
        property string symbol: ""
        property string name: ""
        property bool selected: false
        property var flick: null // unit list scroller, for focus reveal
        signal tapped()
        // Tabbing through the unit list used to walk focus below
        // the Flickable fold, clipped and invisible; reveal the
        // focused row (y is in the column = content coordinates).
        onActiveFocusChanged: if (unitRow.activeFocus && unitRow.flick) {
            if (unitRow.y < unitRow.flick.contentY)
                unitRow.flick.contentY = unitRow.y
            else if (unitRow.y + unitRow.height
                     > unitRow.flick.contentY + unitRow.flick.height)
                unitRow.flick.contentY = unitRow.y + unitRow.height
                                         - unitRow.flick.height
        }
        width: parent ? parent.width : 200; height: 28; radius: Theme.radiusRow
        color: unitRow.selected ? Theme.sidebarSelection
             : unitArea.containsMouse ? Theme.hover : "transparent"
        border.color: unitRow.activeFocus ? Theme.focusRing : "transparent"
        border.width: unitRow.activeFocus ? 1 : 0
        // F8: roving tabindex -- one Tab stop per unit list (the
        // selected row), arrows/Home/End/typeahead move within it.
        activeFocusOnTab: unitRow.selected
        function moveFocus(delta) {
            var rows = unitRow.parent ? unitRow.parent.children : []
            var idx = -1
            for (var i = 0; i < rows.length; ++i) if (rows[i] === unitRow) idx = i
            var j = Math.max(0, Math.min(rows.length - 1, idx + delta))
            if (rows[j]) rows[j].forceActiveFocus()
        }
        Keys.onUpPressed: unitRow.moveFocus(-1)
        Keys.onDownPressed: unitRow.moveFocus(1)
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Home) { unitRow.moveFocus(-9999); event.accepted = true }
            else if (event.key === Qt.Key_End) { unitRow.moveFocus(9999); event.accepted = true }
            else if (event.text && event.text.length === 1
                     && /[a-zA-Z0-9.+-]/.test(event.text)) {
                // F1/F8: typing goes to the value field, or typeahead
                // when it matches a unit name/symbol start.
                var rows = unitRow.parent ? unitRow.parent.children : []
                var hit = null
                for (var i = 0; i < rows.length; ++i)
                    if (rows[i].name && rows[i].name.toLowerCase().indexOf(event.text.toLowerCase()) === 0) { hit = rows[i]; break }
                if (hit && /[a-zA-Z]/.test(event.text)) hit.forceActiveFocus()
                else { convertInput.forceActiveFocus()
                       convertInput.insert(convertInput.cursorPosition, event.text) }
                event.accepted = true } }
        Keys.onSpacePressed: { unitRow.tapped()
                               convertInput.forceActiveFocus() }
        Keys.onReturnPressed: { unitRow.tapped()
                                convertInput.forceActiveFocus() }
        Keys.onEnterPressed: { unitRow.tapped()
                                convertInput.forceActiveFocus() }
        Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 10
               anchors.verticalCenter: parent.verticalCenter
               width: 58; elide: Text.ElideRight; text: unitRow.symbol
               color: unitRow.selected ? (Theme.dark ? "#ff9f0a" : "#b25e00") : Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               font.weight: Font.DemiBold }
        Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 74
               anchors.right: parent.right; anchors.rightMargin: 28
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight; text: unitRow.name; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout }
        GlassIcon { visible: unitRow.selected; name: "check"
               width: 14; height: 14
               anchors.right: parent.right; anchors.rightMargin: 10
               anchors.verticalCenter: parent.verticalCenter
               color: (Theme.dark ? "#ff9f0a" : "#b25e00") }
        MouseArea { id: unitArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: { unitRow.forceActiveFocus(); unitRow.tapped() } }
        Accessible.role: Accessible.ListItem; Accessible.name: unitRow.name
        Accessible.selectable: true
        Accessible.selected: unitRow.selected
        Accessible.description: unitRow.symbol
        Accessible.onPressAction: { unitRow.tapped()
                                    convertInput.forceActiveFocus() }
    }

    // Small glass capsule button (sidebar toggle, programmer toggles).
    component CapsuleBtn: Rectangle {
        id: cap
        property string label: ""
        property bool selected: false
        property bool checkable: false // selected-state capsules only
        // Keyboard activation normally returns focus to the editor
        // so typing continues; buttons that open a sheet/dialog
        // (or live inside one) must opt out or they steal focus
        // back behind the modal surface.
        property bool returnFocus: true
        signal tapped()
        width: capText.implicitWidth + 22; height: 26; radius: 13
        color: !cap.enabled ? Theme.disabledCapsule
             : cap.selected ? Theme.selection
             : capArea.containsMouse ? Theme.capsuleHover : Theme.capsule
        border.color: cap.activeFocus ? Theme.focusRing : Theme.hairline
        border.width: cap.activeFocus ? 1 : 1
        activeFocusOnTab: cap.enabled
        Keys.onPressed: function(event) { win.forwardKey(event) }
        Keys.onSpacePressed: cap.activate()
        Keys.onReturnPressed: cap.activate()
        Keys.onEnterPressed: cap.activate()
        function activate() {
            cap.tapped()
            if (!cap.returnFocus) return
            win.returnFocus()
        }
        scale: capArea.pressed && cap.enabled && !Theme.reduceMotion
               ? Theme.pressScale : 1
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        Text { textFormat: Text.PlainText; id: capText; anchors.centerIn: parent; text: cap.label
               color: !cap.enabled ? Theme.disabledText
                    : cap.selected ? (Theme.dark ? "#ff9f0a" : "#b25e00") : Theme.text
               font.family: Theme.font; font.pixelSize: Theme.callout
               font.weight: cap.selected ? Font.DemiBold : Font.Normal }
        MouseArea { id: capArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: cap.tapped() }
        Accessible.role: Accessible.Button; Accessible.name: cap.label
        Accessible.checkable: cap.checkable
        Accessible.checked: cap.selected
        Accessible.selected: cap.selected
        // Disabled capsules (Copy result with no result, …) must
        // not present as focusable/pressable to AT either.
        Accessible.focusable: cap.enabled
        Accessible.onPressAction: if (cap.enabled) cap.activate()
    }

    // ================= top bar =================
    Item {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: 44; z: 20
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        // No zoomEnabled pin: resizable:true above
                        // makes green live (was grey/dead here).
                        onCloseClicked: win.closeWindow()
                        onMinimiseClicked: win.minimiseWindow()
                        onZoomClicked: {} }
        // History sidebar toggle (shared icon button: tooltip +
        // accentText focus ring the hand-rolled copy lacked).
        GlassGroup {
            id: sidebarBtn
            // F10: rides the sidebar top-right edge when open (f-0328),
            // sits by the traffic lights when closed.
            x: win.showTape ? win.tapeW - width - 10 : 78
            Behavior on x { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.sidebarAnimMs; easing.type: Easing.OutCubic } }
            anchors.verticalCenter: parent.verticalCenter
            GlassSidebarToggle { sidebarOpen: win.showTape
                toolTip: win.showTape ? qsTr("Hide History Sidebar")
                                      : qsTr("Show History Sidebar")
                onToggled: { win.showTape = !win.showTape
                             win.applySize(); win.savePrefs()
                             win.returnFocus() } } }
        Text { textFormat: Text.PlainText; anchors.left: sidebarBtn.right; anchors.leftMargin: 12
               anchors.verticalCenter: parent.verticalCenter
               visible: win.mode === "convert" || win.mode === "notes"
               text: win.mode === "convert" ? qsTr("Convert") : qsTr("Math Notes")
               color: Theme.text; font.family: Theme.font
               font.pixelSize: Theme.title3; font.weight: Font.DemiBold }
        // Mode button: circular glass, drawn mini-calculator glyph.
        // rightMargin 54 reserves the injected GlassWindow tile
        // button (28px at rightMargin 10, z 9995): at 14 the tile
        // columns glyph sat 5px from this calculator glyph and
        // the pair read as one garbled/doubled icon (Dec 26/27).
        Rectangle {
            id: modeBtn
            anchors.right: parent.right; anchors.rightMargin: 54
            anchors.verticalCenter: parent.verticalCenter
            width: 30; height: 30; radius: 15
            scale: modeArea.pressed && !Theme.reduceMotion
                   ? Theme.pressScale : 1
            Behavior on scale { NumberAnimation {
                duration: Theme.reduceMotion ? 0 : Theme.pressMs
                easing.type: Easing.OutCubic } }
            // Bare glyph at rest like the reference; capsule
            // only on hover / menu-open.
            color: modeMenu.shown ? Theme.selection
                 : modeArea.containsMouse ? Theme.capsuleHover
                 : "transparent"
            border.color: modeBtn.activeFocus ? Theme.focusRing
                        : modeMenu.shown || modeArea.containsMouse
                          ? Theme.hairline : "transparent"
            border.width: modeBtn.activeFocus ? 1 : 1
            activeFocusOnTab: true
            Keys.onPressed: function(event) { win.forwardKey(event) }
            Keys.onSpacePressed: modeMenu.shown ? modeMenu.close()
                                                : win.openMenu()
            Keys.onReturnPressed: modeMenu.shown ? modeMenu.close()
                                                 : win.openMenu()
            Keys.onEnterPressed: modeMenu.shown ? modeMenu.close()
                                                 : win.openMenu()
            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
            GlassIcon { anchors.centerIn: parent; name: "calculator"
                        width: 20; height: 20
                        color: modeMenu.shown ? (Theme.dark ? "#ff9f0a" : "#b25e00") : Theme.text }
            MouseArea { id: modeArea; anchors.fill: parent; hoverEnabled: true
                        onClicked: { modeBtn.forceActiveFocus()
                                     modeMenu.shown ? modeMenu.close()
                                                    : win.openMenu() } }
            Accessible.role: Accessible.Button; Accessible.name: qsTr("Mode")
            Accessible.checkable: true
            Accessible.checked: modeMenu.shown
            Accessible.onPressAction: modeMenu.shown ? modeMenu.close()
                                                      : win.openMenu()
        }
    }

    // GlassSidebar cuts out the entire window height. Continue the
    // content surface behind the toolbar when history is visible.
    Rectangle {
        anchors.fill: parent
        z: -9
        radius: win.chromeActive ? Theme.windowRadius : 0
        color: Theme.contentSurface
        visible: tapeSidebar.width > 0
    }
    // ================= body =================
    // Full-height row: the history sidebar material must cover
    // the toolbar strip too. GlassWindow cuts its opaque body
    // out full-height under the registered sidebar pane, so a
    // sidebar starting below the toolbar left a transparent
    // 44px strip showing raw wallpaper (Dec 30 photo: light
    // blue titlebar over a black sidebar). mainArea carries
    // the toolbar offset instead; keypad geometry unchanged.
    Row {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        // ---------- history sidebar ----------
        Item {
            id: tapeSidebar
            visible: width > 1; clip: true
            width: win.tapeW; height: parent.height
            Behavior on width { NumberAnimation {
                duration: Theme.sidebarAnimMs
                easing.type: Easing.OutCubic } }
            // Flush full-height (traffic lights live inside the
            // sidebar material, mac grammar); content starts
            // below the 44px toolbar.
            GlassSidebar { anchors.fill: parent
                Column { anchors.fill: parent; anchors.margins: 12
                         anchors.topMargin: 56; spacing: 10
                    Row { width: parent.width
                          visible: Calc.tapeEntries.length > 0
                        Text { textFormat: Text.PlainText; id: historyTitle; text: qsTr("History")
                               visible: tapeSidebar.width >= 208 && Calc.tapeEntries.length > 0
                               color: Theme.text
                               font.family: Theme.font; font.pixelSize: Theme.title3
                               font.weight: Font.DemiBold
                               anchors.verticalCenter: parent.verticalCenter }
                        Item { width: Math.max(0, parent.width
                                      - (historyTitle.visible ? historyTitle.width : 0)
                                      - (copyTapeBtn.visible ? copyTapeBtn.width + 6 : 0)
                                      - (clearBtn.visible ? clearBtn.width : 0)); height: 1 }
                        CapsuleBtn { id: copyTapeBtn; label: qsTr("Copy")
                                     visible: Calc.tapeEntries.length > 0
                                     anchors.verticalCenter: parent.verticalCenter
                                     onTapped: win.copyTape() }
                        Item { width: 6; height: 1 }
                        CapsuleBtn { id: clearBtn; label: qsTr("Clear")
                                     visible: Calc.tapeEntries.length > 0
                                     returnFocus: false
                                     anchors.verticalCenter: parent.verticalCenter
                                     onTapped: { win.pendingClear = "tape"
                                                 clearDialog.open() } } }
                    Item { width: parent.width
                           height: parent.height - (Calc.tapeEntries.length > 0 ? 36 : 0)
                        GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                               anchors.bottom: emptyTapeText.top
                               anchors.bottomMargin: Theme.space10
                               name: "recents"; width: 28; height: 28
                               visible: Calc.tapeEntries.length === 0
                               color: Theme.muted }
                        Text { textFormat: Text.PlainText; id: emptyTapeText
                               anchors.centerIn: parent; width: parent.width - 20
                               visible: Calc.tapeEntries.length === 0
                               horizontalAlignment: Text.AlignHCenter
                               wrapMode: Text.Wrap
                               text: qsTr("No History")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout }
                        ListView { id: tapeList; anchors.fill: parent; clip: true
                                   spacing: 4; model: Calc.tapeEntries
                            delegate: Rectangle {
                                id: tapeRow
                                required property var modelData
                                required property int index
                                width: tapeList.width; height: 52; radius: Theme.radiusRow
                                color: tapeArea.containsMouse ? Theme.hover : "transparent"
                                border.color: tapeRow.activeFocus
                                              ? Theme.focusRing : "transparent"
                                border.width: tapeRow.activeFocus ? 1 : 0
                                objectName: "localFocus"
                                // F10: roving -- one Tab stop for
                                // the tape, arrows move, Delete removes.
                                activeFocusOnTab: tapeRow.index === tapeList.currentIndex
                                Keys.onUpPressed: win.moveTapeFocus(-1)
                                Keys.onDownPressed: win.moveTapeFocus(1)
                                Keys.onPressed: function(event) {
                                    if (event.key === Qt.Key_Delete) {
                                        win.deleteTapeRow(tapeRow.index)
                                        event.accepted = true }
                                    else win.forwardKey(event) }
                                // Tab walks delegates, not
                                // currentIndex: reveal below-fold rows.
                                onActiveFocusChanged:
                                    if (tapeRow.activeFocus)
                                        tapeList.positionViewAtIndex(
                                            tapeRow.index, ListView.Contain)
                                function activate() {
                                    win.setMode("basic")
                                    win.expr = String(tapeRow.modelData.result)
                                        .replace(/,/g, "").replace(/ [^0-9.]+$/, "")
                                    win.justEvaluated = false
                                    win.refreshPreview()
                                    win.refocusKeys() }
                                Keys.onSpacePressed: tapeRow.activate()
                                Keys.onReturnPressed: tapeRow.activate()
                                Keys.onEnterPressed: tapeRow.activate()
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTr("Reuse result %1")
                                    .arg(tapeRow.modelData.result)
                                Accessible.description: tapeRow.modelData.expr
                                Accessible.onPressAction: tapeRow.activate()
                                Column { anchors.left: parent.left; anchors.leftMargin: 10
                                         anchors.right: parent.right; anchors.rightMargin: 30
                                         anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideLeft
                                           horizontalAlignment: Qt.application.layoutDirection === Qt.RightToLeft ? Text.AlignLeft : Text.AlignRight
                                           text: win.sep(tapeRow.modelData.expr); color: Theme.muted
                                           font.family: Theme.monoFont
                                           font.pixelSize: Theme.subhead }
                                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideLeft
                                           horizontalAlignment: Qt.application.layoutDirection === Qt.RightToLeft ? Text.AlignLeft : Text.AlignRight
                                           text: "= " + win.sep(tapeRow.modelData.result)
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.title3
                                           font.weight: Font.Medium } }
                                Rectangle { anchors.right: parent.right; anchors.rightMargin: 6
                                            anchors.top: parent.top; anchors.topMargin: 6
                                            id: tapeDelete
                                            width: 20; height: 20; radius: 10; z: 2
                                            color: tapeDeleteArea.containsMouse
                                                   ? Theme.capsuleHover
                                                   : Theme.capsule
                                            border.color: tapeDelete.activeFocus
                                                          ? Theme.focusRing
                                                          : "transparent"
                                            border.width: tapeDelete.activeFocus
                                                          ? 1 : 0
                                            visible: tapeArea.containsMouse
                                                     || tapeDelete.activeFocus
                                            objectName: "localFocus"
                                            activeFocusOnTab: false // roving row owns Tab; AT press still works
                                            onActiveFocusChanged:
                                                if (tapeDelete.activeFocus)
                                                    tapeList.positionViewAtIndex(
                                                        tapeRow.index,
                                                        ListView.Contain)
                                            scale: tapeDeleteArea.pressed
                                                   && !Theme.reduceMotion
                                                   ? Theme.pressScaleIcon : 1
                                            Behavior on scale { NumberAnimation {
                                                duration: Theme.reduceMotion
                                                          ? 0 : Theme.pressMs
                                                easing.type: Easing.OutCubic } }
                                            Keys.onSpacePressed:
                                                win.deleteTapeRow(tapeRow.index)
                                            Keys.onReturnPressed:
                                                win.deleteTapeRow(tapeRow.index)
                                            Keys.onEnterPressed:
                                                win.deleteTapeRow(tapeRow.index)
                                            Accessible.role: Accessible.Button
                                            Accessible.name: qsTr("Remove %1 from history")
                                                .arg(tapeRow.modelData.result)
                                            Accessible.onPressAction:
                                                win.deleteTapeRow(tapeRow.index)
                                    GlassIcon { anchors.centerIn: parent
                                           name: "x"; width: 11; height: 11
                                           color: Theme.muted }
                                    MouseArea { id: tapeDeleteArea
                                        anchors.fill: parent; anchors.margins: -4
                                        hoverEnabled: true
                                        onClicked: win.deleteTapeRow(tapeRow.index) } }
                                MouseArea { id: tapeArea; anchors.fill: parent
                                            hoverEnabled: true; z: -1
                                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: function(mouse) {
                                        if (mouse.button === Qt.RightButton)
                                            win.deleteTapeRow(tapeRow.index)
                                        else tapeRow.activate() } } } } } } }
        }

        Item {
            id: mainArea
            // F10: follow the animated sidebar width (no gap/overlap
            // during the slide); F3 minimum keeps this non-negative.
            width: Math.max(0, parent.width - tapeSidebar.width)
            y: 44; height: parent.height - 44
            SequentialAnimation { id: modeFade
                NumberAnimation { target: mainArea; property: "opacity"
                                  to: 0.3; duration: Theme.fadeMs / 2 }
                NumberAnimation { target: mainArea; property: "opacity"
                                  to: 1; duration: Theme.fadeMs } }

            // ---------- calculator (basic / scientific / programmer) ----------
            Column {
                id: calcCol
                LayoutMirroring.enabled: false // digit order stays LTR
                LayoutMirroring.childrenInherit: true
                visible: win.mode === "basic" || win.mode === "scientific"
                         || win.mode === "programmer"
                anchors.fill: parent
                anchors.leftMargin: 16; anchors.rightMargin: 16
                anchors.bottomMargin: 14; spacing: 8
                readonly property int cols: win.mode === "scientific" ? 10
                                          : win.mode === "programmer" ? 7 : 4
                readonly property real gap: 8
                readonly property real keyW: (width - (cols - 1) * gap) / cols
                readonly property real keyH: win.mode === "basic" ? keyW : 44

                // Right-aligned display, no slab.
                Item { width: parent.width
                       height: win.mode === "programmer" ? 78 : 64
                    Text { textFormat: Text.PlainText; id: subDisplay
                           anchors.right: parent.right; anchors.top: parent.top
                           width: parent.width; horizontalAlignment: Qt.application.layoutDirection === Qt.RightToLeft ? Text.AlignLeft : Text.AlignRight
                           // Expression tail is the live end:
                           // elide the head, never the newest input.
                           elide: Text.ElideLeft
                           text: win.errorText.length ? win.errorText
                                                      : win.displaySub()
                           color: win.errorText.length ? Theme.dangerText
                                                       : Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.callout
                           Accessible.role: win.errorText.length
                               ? Accessible.AlertMessage : Accessible.StaticText
                           Accessible.name: win.errorText.length
                               ? win.errorText : win.displaySub() }
                    Text { textFormat: Text.PlainText; id: mainDisplay
                           anchors.right: parent.right; anchors.bottom: parent.bottom
                           width: parent.width; horizontalAlignment: Qt.application.layoutDirection === Qt.RightToLeft ? Text.AlignLeft : Text.AlignRight
                           // Fit, never elide: ElideLeft hid the most
                           // significant digits of a long result.
                           fontSizeMode: Text.HorizontalFit
                           minimumPixelSize: 14
                           text: win.displayMain(); color: Theme.text
                           font.family: Theme.font; font.weight: Font.Normal
                           font.pixelSize: text.length <= 8 ? 36
                               : text.length <= 11 ? 34
                               : text.length <= 15 ? 28
                               : text.length <= 20 ? 23 : 19
                           Accessible.role: Accessible.StaticText
                           Accessible.name: qsTr("Display %1").arg(win.displayMain()) }
                    // F4: right-click display copies (Ctrl+C parity).
                    MouseArea { anchors.fill: parent
                                acceptedButtons: Qt.RightButton
                                onClicked: win.copyDisplay() }
                }

                // Programmer strip: ASCII/Unicode · Hide Binary · base
                Row { visible: win.mode === "programmer"; spacing: 8
                    CapsuleBtn { id: asciiBtn; label: qsTr("ASCII"); checkable: true
                                 selected: !win.progUnicode
                                 onTapped: { win.progUnicode = false
                                             win.savePrefs() } }
                    CapsuleBtn { id: unicodeBtn; label: qsTr("Unicode"); checkable: true
                                 selected: win.progUnicode
                                 onTapped: { win.progUnicode = true
                                             win.savePrefs() } }
                    Item { height: 1
                           width: Math.max(4, calcCol.width - asciiBtn.width
                               - unicodeBtn.width - binaryBtn.width
                               - baseRow.width - 32) }
                    CapsuleBtn { id: binaryBtn
                                 label: win.showBinary ? qsTr("Hide Binary")
                                                       : qsTr("Show Binary")
                                 onTapped: { win.showBinary = !win.showBinary
                                             win.applySize(); win.savePrefs() } }
                    Row { id: baseRow; spacing: 2
                        Repeater { model: [8, 10, 16]
                            CapsuleBtn { required property int modelData; checkable: true
                                         label: String(modelData)
                                         selected: win.progBase === modelData
                                         onTapped: win.progSetBase(modelData) } } }
                }
                // Binary strip: 64 bits, groups of four, click a bit.
                // One Tab stop for the whole strip (32 tabbable cells
                // would bury Tab order, MiniMonth pattern): arrows
                // move the roving bit (bits run 31→0 left to right,
                // so Left raises the bit number), Space toggles it.
                Column { id: bitStrip
                         visible: win.mode === "programmer" && win.showBinary
                         width: parent.width; spacing: 3
                         objectName: "localFocus"
                         activeFocusOnTab: visible
                         Accessible.role: Accessible.Grouping
                         Accessible.name: qsTr("Binary bits")
                         Accessible.description: qsTr("Arrow keys move between bits. Space toggles the highlighted bit.")
                         Keys.onLeftPressed:
                             win.bitFocus = Math.min(31, win.bitFocus + 1)
                         Keys.onRightPressed:
                             win.bitFocus = Math.max(0, win.bitFocus - 1)
                         Keys.onUpPressed:
                             win.bitFocus = Math.min(31, win.bitFocus + 8)
                         Keys.onDownPressed:
                             win.bitFocus = Math.max(0, win.bitFocus - 8)
                         Keys.onSpacePressed: win.progToggleBit(win.bitFocus)
                         Keys.onReturnPressed: win.progToggleBit(win.bitFocus)
                         Keys.onEnterPressed: win.progToggleBit(win.bitFocus)
                         Keys.onPressed: function(event) {
                             if (/^[0-9a-fA-F]$/.test(event.text || "")
                                     || "+-*/".indexOf(event.text || "") >= 0)
                                 win.forwardKey(event)
                             else if (event.key === Qt.Key_Home) {
                                 win.bitFocus = 31; event.accepted = true }
                             else if (event.key === Qt.Key_End) {
                                 win.bitFocus = 0; event.accepted = true } }
                    Repeater { model: [32, 0]
                        Column { id: bitBlock; required property int modelData
                                 width: calcCol.width; spacing: 1
                            Row { spacing: 10
                                Repeater { model: 8
                                    Row { id: bitGroup; required property int index
                                          spacing: 0
                                        Repeater { model: 4
                                            Item { id: bitCell
                                                   required property int index
                                                   readonly property int bit:
                                                       bitBlock.modelData + 31
                                                       - (bitGroup.index * 4
                                                          + index)
                                                   width: (calcCol.width - 70) / 32
                                                   height: 17
                                                Rectangle { anchors.fill: parent
                                                    radius: Theme.radiusChip
                                                    // Roving keyboard bit
                                                    // ring, only while the
                                                    // strip holds focus.
                                                    border.color: Theme.focusRing
                                                    border.width: bitStrip.activeFocus
                                                        && bitCell.bit === win.bitFocus
                                                        ? 1 : 0
                                                    color: bitStrip.activeFocus
                                                           && bitCell.bit === win.bitFocus
                                                           ? Theme.selection
                                                           : bitArea.containsMouse
                                                           && bitCell.bit < 32
                                                           ? Theme.hover
                                                           : "transparent"
                                                    Behavior on color {
                                                        ColorAnimation {
                                                            duration: Theme.hoverMs } } }
                                                // Bits 63–32 are unused
                                                // placeholders ("·"): not
                                                // dead checkboxes for AT.
                                                Accessible.ignored: bitCell.bit >= 32
                                                Accessible.role: Accessible.CheckBox
                                                Accessible.name: qsTr("Bit %1")
                                                    .arg(bitCell.bit)
                                                Accessible.checkable: bitCell.bit < 32
                                                Accessible.checked: bitCell.bit < 32
                                                    && ((win.progValue >>> bitCell.bit) & 1) === 1
                                                Accessible.onPressAction:
                                                    if (bitCell.bit < 32)
                                                        win.progToggleBit(bitCell.bit)
                                                Text { textFormat: Text.PlainText; anchors.centerIn: parent
                                                       text: bitCell.bit >= 32 ? "·"
                                                           : ((win.progValue >>> bitCell.bit) & 1) ? "1" : "0"
                                                       color: text === "1" ? Theme.text : Theme.muted
                                                       opacity: bitCell.bit >= 32 ? 0.45
                                                              : text === "1" ? 1 : 0.75
                                                       font.family: Theme.monoFont; font.pixelSize: Theme.subhead }
                                                MouseArea { id: bitArea
                                                            anchors.fill: parent
                                                            hoverEnabled: true
                                                            enabled: bitCell.bit < 32
                                                            // Keep the roving
                                                            // bit where the
                                                            // mouse last was.
                                                            onClicked: {
                                                                win.bitFocus = bitCell.bit
                                                                win.progToggleBit(bitCell.bit) } } } } } }
                            }
                            Item { width: parent.width; height: 13
                                Text { textFormat: Text.PlainText; x: 0; text: String(bitBlock.modelData + 31)
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.caption }
                                Text { textFormat: Text.PlainText; x: parent.width / 2 - 6
                                       text: String(bitBlock.modelData + 15)
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.caption }
                                Text { textFormat: Text.PlainText; anchors.right: parent.right
                                       text: String(bitBlock.modelData)
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.caption } } } }
                }

                // Keypad
                Column { id: keypadCol; spacing: calcCol.gap
                    signal keyTapped(string a)
                    onKeyTapped: function(a) { win.press(a); win.refocusKeys() }
                    Repeater {
                        model: win.mode === "scientific" ? win.sciRows()
                             : win.mode === "programmer" ? win.progRows()
                             : win.basicRows()
                        Row { id: keyRow; required property var modelData
                              spacing: calcCol.gap
                            Repeater { model: keyRow.modelData
                                Key { required property var modelData
                                      label: modelData.l; act: modelData.a
                                      kind: modelData.k
                                      keyW: calcCol.keyW * (modelData.s || 1)
                                            + calcCol.gap * ((modelData.s || 1) - 1)
                                      keyH: calcCol.keyH
                                      active: (modelData.k === "op"
                                               && (win.pendingOp === modelData.a
                                                   || win.progPending === modelData.a))
                                              || (modelData.a === "second" && win.second)
                                              || (modelData.a === "("
                                                  && win.progStack.length > 0)
                                      keyEnabled: win.mode !== "programmer"
                                          || ((!/^[0-9A-F]$/.test(modelData.a)
                                               || parseInt(modelData.a, 16) < win.progBase)
                                              && !(modelData.a === "ff"
                                                   && win.progBase !== 16))
                                      onTapped: function(a) {
                                          parent.parent.keyTapped(a) } } } } }
                }
                Item { width: 1; height: 1 }
            }

            // ---------- converter ----------
            Column {
                visible: win.mode === "convert"
                anchors.fill: parent; anchors.margins: 20; anchors.topMargin: 6
                spacing: 14
                Flow { width: parent.width; spacing: 6
                    Repeater { model: Calc.categories()
                        CapsuleBtn { required property string modelData; checkable: true
                                     label: modelData
                                     selected: win.category === modelData
                                     onTapped: win.setCategory(modelData) } } }
                // Currency adds the rate editor below: 288 here
                // pushed Copy/Add past the window bottom.
                Item { width: parent.width
                       height: win.category === "Currency" ? 268 : 356
                    Rectangle { width: (parent.width - 56) / 2; height: parent.height
                                radius: Theme.radiusCard; color: Theme.grouped
                                border.color: Theme.hairline; border.width: 1
                        Column { anchors.fill: parent; anchors.margins: 14; spacing: 8
                            Text { textFormat: Text.PlainText; text: qsTr("From"); color: Theme.muted
                                   font.family: Theme.font; font.pixelSize: Theme.subhead
                                   font.weight: Font.DemiBold }
                            Rectangle { width: parent.width; height: 52; radius: Theme.radiusMedia
                                        color: Theme.contentGlass
                                        border.color: convertInput.activeFocus
                                            ? Theme.focusRing : Theme.separator
                                        border.width: convertInput.activeFocus
                                            ? 1 : 1
                                TextInput { id: convertInput; anchors.fill: parent
                                            anchors.leftMargin: 14; anchors.rightMargin: 14
                                            verticalAlignment: TextInput.AlignVCenter; clip: true
                                            text: "1"; color: Theme.text
                                            selectionColor: Theme.selection
                                            selectedTextColor: Theme.text
                                            font.family: Theme.font
                                            font.pixelSize: Theme.largeTitle
                                            font.weight: Font.Light
                                            Accessible.role: Accessible.EditableText
                                            Accessible.name: qsTr("Value to convert from %1").arg(win.fromUnit)
                                            onTextChanged: win.doConvert(false)
                                            onAccepted: win.doConvert(true) } }
                            Flickable { id: fromFlick; width: parent.width; clip: true
                                        height: win.category === "Currency" ? 150 : 238
                                        contentHeight: fromUnits.implicitHeight
                                Rectangle { id: fromScrollThumb; width: 4; radius: 2
                                    visible: fromFlick.contentHeight > fromFlick.height
                                    x: fromFlick.width - 5
                                    y: fromFlick.contentY + (fromFlick.contentHeight > 0
                                        ? fromFlick.contentY / fromFlick.contentHeight * fromFlick.height : 0)
                                    height: Math.max(24, fromFlick.height * fromFlick.height
                                                     / Math.max(1, fromFlick.contentHeight))
                                    color: Theme.muted; opacity: 0.6; z: 5 }
                                Column { id: fromUnits; width: parent.width; spacing: 2
                                    Repeater { model: Calc.units(win.category)
                                        UnitRow { required property string modelData
                                            symbol: modelData
                                            name: Calc.unitName(win.category, modelData)
                                            selected: win.fromUnit === modelData
                                            flick: fromFlick
                                            onTapped: { win.fromUnit = modelData
                                                        win.doConvert(false) } } } } } } }
                    Rectangle { anchors.centerIn: parent; width: 44; height: 44
                                radius: 22; z: 3
                                color: Theme.increaseContrast ? "#b25e00"
                                     : swapArea.containsMouse ? "#f08c00" : "#ff9f0a"
                                border.color: activeFocus ? Theme.focusRing
                                                          : Theme.hairline
                                border.width: activeFocus ? 1 : 1
                                activeFocusOnTab: true
                                Keys.onSpacePressed: swapArea.doSwap()
                                Keys.onReturnPressed: swapArea.doSwap()
                                Keys.onEnterPressed: swapArea.doSwap()
                                scale: swapArea.pressed && !Theme.reduceMotion ? Theme.pressScale : 1
                                Behavior on scale { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0 : Theme.pressMs } }
                        GlassIcon { id: swapGlyph; anchors.centerIn: parent
                               // Crossing arrows = swap; the old
                               // "sort" glyph is bars + arrow.
                               name: "shuffle"; width: 20; height: 20
                               color: "#1c1c20"
                               property real spin: 0
                               rotation: spin
                               Behavior on rotation { NumberAnimation {
                                   duration: Theme.springMs
                                   easing.type: Easing.OutCubic } } }
                        MouseArea { id: swapArea; anchors.fill: parent; hoverEnabled: true
                            function doSwap() {
                                swapGlyph.spin += 180
                                var t = win.fromUnit; win.fromUnit = win.toUnit
                                win.toUnit = t; win.doConvert(false) }
                            onClicked: { parent.forceActiveFocus()
                                         doSwap() } }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Swap units")
                        Accessible.onPressAction: swapArea.doSwap() }
                    Rectangle { anchors.right: parent.right
                                width: (parent.width - 56) / 2; height: parent.height
                                radius: Theme.radiusCard; color: Theme.grouped
                                border.color: Theme.hairline; border.width: 1
                        Column { anchors.fill: parent; anchors.margins: 14; spacing: 8
                            Text { textFormat: Text.PlainText; text: qsTr("To"); color: Theme.muted
                                   font.family: Theme.font; font.pixelSize: Theme.subhead
                                   font.weight: Font.DemiBold }
                            Rectangle { width: parent.width; height: 52; radius: Theme.radiusMedia
                                        color: Theme.contentGlass
                                        border.color: Theme.separator; border.width: 1
                                Text { textFormat: Text.PlainText; id: convertResultText
                                       anchors.left: parent.left; anchors.leftMargin: 14
                                       anchors.verticalCenter: parent.verticalCenter
                                       width: parent.width - 28
                                       Accessible.role: Accessible.AlertMessage
                                       Accessible.name: qsTr("Converted result %1 %2").arg(win.convertResult).arg(win.toUnit)
                                       fontSizeMode: Text.HorizontalFit
                                       minimumPixelSize: 11
                                       text: win.convertResult; color: Theme.text
                                       font.family: Theme.font; font.weight: Font.Light
                                       font.pixelSize: text.length <= 10
                                           ? Theme.largeTitle
                                           : text.length <= 15 ? Theme.title1
                                                               : Theme.title2 } }
                            Flickable { id: toFlick; width: parent.width; clip: true
                                        height: win.category === "Currency" ? 150 : 238
                                        contentHeight: toUnits.implicitHeight
                                Rectangle { id: toScrollThumb; width: 4; radius: 2
                                    visible: toFlick.contentHeight > toFlick.height
                                    x: toFlick.width - 5
                                    y: toFlick.contentY + (toFlick.contentHeight > 0
                                        ? toFlick.contentY / toFlick.contentHeight * toFlick.height : 0)
                                    height: Math.max(24, toFlick.height * toFlick.height
                                                     / Math.max(1, toFlick.contentHeight))
                                    color: Theme.muted; opacity: 0.6; z: 5 }
                                Column { id: toUnits; width: parent.width; spacing: 2
                                    Repeater { model: Calc.units(win.category)
                                        UnitRow { required property string modelData
                                            symbol: modelData
                                            name: Calc.unitName(win.category, modelData)
                                            selected: win.toUnit === modelData
                                            flick: toFlick
                                            onTapped: { win.toUnit = modelData
                                                        win.doConvert(false) } } } } } } } }
                Column { visible: win.category === "Currency"
                         width: parent.width; spacing: 6
                    Row { spacing: 8
                        Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                               text: qsTr("Your manual rate — 1 USD =")
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.callout }
                        Rectangle { width: 96; height: Theme.fieldH
                                    radius: Theme.radiusCapsule
                                    color: Theme.capsule
                                    border.color: rateValueInput.activeFocus
                                        ? Theme.focusRing : Theme.separator
                                    border.width: rateValueInput.activeFocus
                                        ? 1 : 1
                            TextInput { id: rateValueInput; anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        verticalAlignment: TextInput.AlignVCenter
                                        clip: true; color: Theme.text
                                        selectionColor: Theme.selection
                                        selectedTextColor: Theme.text
                                        font.family: Theme.font
                                        font.pixelSize: Theme.callout
                                        Accessible.role: Accessible.EditableText
                                        Accessible.name: qsTr("Manual rate value") } }
                        Rectangle { width: 72; height: Theme.fieldH
                                    radius: Theme.radiusCapsule
                                    color: Theme.capsule
                                    border.color: rateCodeInput.activeFocus
                                        ? Theme.focusRing : Theme.separator
                                    border.width: rateCodeInput.activeFocus
                                        ? 1 : 1
                            TextInput { id: rateCodeInput; anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        verticalAlignment: TextInput.AlignVCenter
                                        clip: true; color: Theme.text
                                        selectionColor: Theme.selection
                                        selectedTextColor: Theme.text
                                        font.family: Theme.font
                                        font.pixelSize: Theme.callout
                                        Accessible.role: Accessible.EditableText
                                        Accessible.name: qsTr("Currency code") }
                            Text { textFormat: Text.PlainText; anchors.left: parent.left
                                   anchors.leftMargin: 10
                                   anchors.verticalCenter: parent.verticalCenter
                                   visible: rateCodeInput.text.length === 0
                                   text: "INR"; color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.callout } }
                        CapsuleBtn { label: qsTr("Save rate")
                                     anchors.verticalCenter: parent.verticalCenter
                                     onTapped: {
                                         var code = rateCodeInput.text.trim().toUpperCase() || "INR" // placeholder is the actual default (F8)
                                         var v = win.parseStrictNumber(rateValueInput.text)
                                         if (Calc.setCurrencyRate(code, v)) {
                                             win.refreshRates()
                                             win.doConvert(false)
                                         } else win.rateStatus = qsTr("Not saved — use a listed code (not USD, the base) and a rate above 0.") } }
                        CapsuleBtn { label: qsTr("Clear rate")
                                     anchors.verticalCenter: parent.verticalCenter
                                     onTapped: {
                                         var code = rateCodeInput.text.trim().toUpperCase() || "INR" // placeholder is the actual default (F8)
                                         if (Calc.clearCurrencyRate(code)) {
                                             win.refreshRates()
                                             win.doConvert(false)
                                         } else win.rateStatus = qsTr("No saved rate for that code.") } } }
                    Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                           Accessible.role: Accessible.AlertMessage
                           Accessible.name: win.rateStatus
                           text: win.rateStatus; color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.callout } }
                Row { width: parent.width; spacing: 10
                    Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                           width: parent.width - 222; elide: Text.ElideRight
                           Accessible.role: Accessible.StaticText
                           Accessible.name: win.convertFormula
                           text: win.convertFormula
                           color: win.convertResult === "—"
                                  && convertInput.text.trim().length > 0
                                  ? Theme.dangerText : Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.callout }
                    // No result ("—": bad input / no rate) means
                    // there is nothing to copy or keep; these used
                    // to stay live and copy the dash itself.
                    CapsuleBtn { label: qsTr("Copy result")
                                 enabled: win.convertResult !== "—"
                                 anchors.verticalCenter: parent.verticalCenter
                                 onTapped: Calc.copyText(win.convertResult + " " + win.toUnit) }
                    CapsuleBtn { label: qsTr("Add to history")
                                 enabled: win.convertResult !== "—"
                                 anchors.verticalCenter: parent.verticalCenter
                                 onTapped: win.doConvert(true) } }
            }

            // ---------- math notes ----------
            Item {
                visible: win.mode === "notes"
                anchors.fill: parent; anchors.margins: 20; anchors.topMargin: 6
                Column { anchors.fill: parent; spacing: 10
                    Text { textFormat: Text.PlainText; id: notesIntro; width: parent.width
                           wrapMode: Text.Wrap
                           text: qsTr("One calculation per line — answers on the right; click an answer to copy it with its unit. “rent = 12400” names a variable; “trip = 5 km”, then “trip in mi”, converts it. “5 km in miles”, “100 cm to m”, “72 f in c”, “2 kg in lb” and “1 GiB in MiB” (GiB ≠ GB) convert directly, spelled-out numbers work too (“five km in miles”, “twenty-five + three”), and “y = x^2” graphs. Unknown or mixed units show an error, currency converts only at manual rates you save in Convert (never fetched), other lines stay as notes.")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout }
                    Rectangle { width: parent.width
                                height: parent.height - notesIntro.height
                                        - notesFooter.height - 20
                                radius: Theme.radiusCard; color: Theme.grouped
                                border.color: Theme.hairline; border.width: 1
                        Row { anchors.fill: parent; anchors.margins: 16; spacing: 14
                            Flickable { id: notesFlick
                                        width: parent.width - 180; height: parent.height
                                        clip: true
                                        contentWidth: Math.max(width, notesEdit.width)
                                        contentHeight: Math.max(height, notesEdit.implicitHeight)
                                Rectangle { id: notesScrollThumb; width: 4; radius: 2
                                    visible: notesFlick.contentHeight > notesFlick.height
                                    x: notesFlick.contentX + notesFlick.width - 5
                                    y: notesFlick.contentY + (notesFlick.contentHeight > 0
                                        ? notesFlick.contentY / notesFlick.contentHeight * notesFlick.height : 0)
                                    height: Math.max(24, notesFlick.height * notesFlick.height
                                                     / Math.max(1, notesFlick.contentHeight))
                                    color: Theme.muted; opacity: 0.6; z: 5 }
                                TextEdit { id: notesEdit
                                           width: Math.max(notesFlick.width, implicitWidth)
                                           // Fill the pane: clicks below
                                           // the last line must focus too.
                                           height: Math.max(notesFlick.height,
                                                            implicitHeight)
                                           selectByMouse: true
                                           color: Theme.text; selectionColor: Theme.selection
                                           font.family: Theme.font; font.pixelSize: Theme.title3
                                           wrapMode: TextEdit.NoWrap
                                           textFormat: TextEdit.PlainText
                                           // F2: caret ensure-visible both axes.
                                           onCursorRectangleChanged: {
                                               var r = cursorRectangle
                                               if (r.y < notesFlick.contentY)
                                                   notesFlick.contentY = r.y
                                               else if (r.y + r.height > notesFlick.contentY + notesFlick.height)
                                                   notesFlick.contentY = r.y + r.height - notesFlick.height
                                               if (r.x < notesFlick.contentX)
                                                   notesFlick.contentX = r.x
                                               else if (r.x + r.width > notesFlick.contentX + notesFlick.width)
                                                   notesFlick.contentX = r.x + r.width - notesFlick.width }
                                           Accessible.role: Accessible.EditableText
                                           Accessible.name: qsTr("Math Notes")
                                           Accessible.description: qsTr("One calculation per line. Answers appear on the right.")
                                           text: "12400 / 4\n2380 + 1450 + 620\n85000 × 15%"
                                           onTextChanged: if (win.notesReady
                                                              && !win.demoSeed)
                                                              Calc.notes = text } }
                            Rectangle { width: 1; height: parent.height
                                        color: Theme.separator }
                            FontMetrics { id: notesMetrics
                                          font.family: Theme.font
                                          font.pixelSize: Theme.title3 }
                            Item { width: 150; height: parent.height
                                   clip: true
                                Column { width: 150; spacing: 0
                                         y: -notesFlick.contentY
                                    Repeater { model: win.notesAnswers(notesEdit.text)
                                        Text { textFormat: Text.PlainText; id: answerText
                                               required property string modelData
                                               required property int index
                                               width: 150
                                               height: notesMetrics.height
                                               horizontalAlignment: Qt.application.layoutDirection === Qt.RightToLeft ? Text.AlignLeft : Text.AlignRight
                                               elide: Text.ElideLeft
                                               verticalAlignment: Text.AlignVCenter
                                               text: modelData
                                               color: Theme.dark ? "#ff9f0a"
                                                                 : "#b25e00"
                                               font.family: Theme.font
                                               font.pixelSize: Theme.title3
                                               font.weight: Font.Medium
                                               // Click an answer to copy it,
                                               // unit included ("3.106… mi",
                                               // "22.22… °C"); errors/notes
                                               // are not copyable results.
                                               readonly property bool copyable:
                                                   modelData.startsWith("= ")
                                               font.underline: copyable
                                                   && (answerArea.containsMouse
                                                       || answerText.activeFocus)
                                               objectName: "localFocus"
                                               activeFocusOnTab: copyable
                                               // Answers mirror the
                                               // editor scroll; Tab to
                                               // one below the fold
                                               // must scroll it (and
                                               // its line) into view.
                                               onActiveFocusChanged:
                                                   if (answerText.activeFocus) {
                                                       var y = answerText.index
                                                           * answerText.height
                                                       if (y < notesFlick.contentY)
                                                           notesFlick.contentY = y
                                                       else if (y + answerText.height
                                                                > notesFlick.contentY
                                                                  + notesFlick.height)
                                                           notesFlick.contentY =
                                                               y + answerText.height
                                                               - notesFlick.height
                                                   }
                                               // Guarded like the press
                                               // action: focus can outlive
                                               // an edit that turns the
                                               // answer into an error.
                                               Keys.onPressed: function(event) {
                                                   if (event.text && event.text.length === 1
                                                           && event.key !== Qt.Key_Space) {
                                                       notesEdit.forceActiveFocus()
                                                       notesEdit.insert(notesEdit.cursorPosition, event.text)
                                                       event.accepted = true } }
                                               Keys.onSpacePressed:
                                                   if (answerText.copyable)
                                                       Calc.copyText(
                                                           answerText.modelData.substring(2))
                                               Keys.onReturnPressed:
                                                   if (answerText.copyable)
                                                       Calc.copyText(
                                                           answerText.modelData.substring(2))
                                               Keys.onEnterPressed:
                                                   if (answerText.copyable)
                                                       Calc.copyText(
                                                           answerText.modelData.substring(2))
                                               // Only a copyable answer
                                               // is a button. Errors,
                                               // "Graph" and plain notes
                                               // were dead Buttons to AT
                                               // (press did nothing);
                                               // blank lines are ignored.
                                               Accessible.ignored:
                                                   modelData.length === 0
                                               Accessible.role: copyable
                                                   ? Accessible.Button
                                                   : Accessible.StaticText
                                               Accessible.focusable: copyable
                                               Accessible.name: copyable
                                                   ? qsTr("Copy answer %1").arg(modelData.substring(2))
                                                   : modelData
                                               Accessible.description:
                                                   modelData === "Graph"
                                                   ? qsTr("Graphable line. Use the Graph button below.")
                                                   : ""
                                               Accessible.onPressAction:
                                                   if (answerText.copyable)
                                                       Calc.copyText(
                                                           answerText.modelData.substring(2))
                                               MouseArea { id: answerArea
                                                   anchors.fill: parent
                                                   hoverEnabled: true
                                                   enabled: answerText.copyable
                                                   cursorShape: Qt.PointingHandCursor
                                                   onClicked: Calc.copyText(
                                                       answerText.modelData.substring(2)) } } } } } } }
                    Row { id: notesFooter; width: parent.width; spacing: 10
                        Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                               width: Math.max(0, parent.width
                                   - copyAnswersBtn.width
                                   - clearNotesBtn.width
                                   - (graphBtn.visible
                                      ? graphBtn.width + 30 : 20))
                               elide: Text.ElideRight
                               text: qsTr("Same parser as the keypad: π, sqrt( ), %, variables, DEG/RAD, units with in/to.")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead }
                        CapsuleBtn { id: graphBtn; label: qsTr("Graph")
                                     returnFocus: false
                                     visible: win.graphCount() > 0
                                     anchors.verticalCenter: parent.verticalCenter
                                     onTapped: { win.graphReadout = ""
                                                 win.graphTraceX = null
                                                 win.graphSaveStatus = ""
                                                 graphSheet.open()
                                                 graphCanvas.forceActiveFocus()
                                                 graphCanvas.requestPaint() } }
                        CapsuleBtn { id: copyAnswersBtn
                                     label: qsTr("Copy answers")
                                     anchors.verticalCenter: parent.verticalCenter
                            onTapped: {
                                var lines = notesEdit.text.split("\n")
                                var answers = win.notesAnswers(notesEdit.text)
                                var out = new Array()
                                for (var i = 0; i < lines.length; i++) {
                                    var a = answers[i] || ""
                                    out[out.length] = a
                                        ? lines[i].trim() + " " + a : lines[i]
                                }
                                Calc.copyText(out.join("\n")) } }
                        CapsuleBtn { id: clearNotesBtn; label: qsTr("Clear")
                                     returnFocus: false
                                     anchors.verticalCenter: parent.verticalCenter
                                     onTapped: { win.pendingClear = "notes"
                                                 clearDialog.open() } } } }
            }
        }
    }

    // ================= mode menu =================
    // Shared GlassContextMenu (the previous hand-rolled Rectangle had
    // no model/openAt/shown/close, so clicking the mode button threw
    // and never opened; only the --menu screenshot flag masked it).
    GlassDialog { id: clearDialog; destructive: true
                  title: win.pendingClear === "notes"
                         ? qsTr("Clear Math Notes?") : qsTr("Clear history?")
                  message: win.pendingClear === "notes"
                      ? qsTr("The note and its answers will be removed. This cannot be undone.")
                      : qsTr("All kept calculations will be removed. This cannot be undone.")
                  confirmLabel: qsTr("Clear")
                  onConfirmed: {
                      if (win.pendingClear === "notes") notesEdit.text = ""
                      else Calc.clearTape()
                  } }
    // ================= Math Notes graph sheet =================
    GlassSheet { id: graphSheet; title: qsTr("Graph")
                 sheetWidth: 520; sheetHeight: 470
        Column { anchors.fill: parent; spacing: 10
          // Opaque on purpose: this card is grabbed as the exported PNG.
          Rectangle { id: graphCard; width: parent.width
                      height: graphCol.implicitHeight + 28
                      radius: Theme.radiusCard; color: Theme.content
                      border.color: Theme.hairline; border.width: 1
            Column { id: graphCol; spacing: 10
                     anchors.left: parent.left; anchors.right: parent.right
                     anchors.top: parent.top
                     anchors.margins: 14
            Canvas { id: graphCanvas; width: parent.width; height: 300
                // Keyboard trace (was hover-only): Tab here, arrows
                // move the same rule/dots/readout the mouse drives.
                objectName: "localFocus"
                activeFocusOnTab: graphSheet.shown
                Accessible.role: Accessible.StaticText
                Accessible.name: qsTr("Graph")
                Accessible.description: win.graphReadout.length > 0
                    ? win.graphReadout
                    : qsTr("Arrow keys trace values.")
                Keys.onLeftPressed: win.updateGraphTrace(Math.max(
                    -win.graphDomain,
                    (win.graphTraceX === null ? 0 : win.graphTraceX)
                        - win.graphDomain / 25))
                Keys.onRightPressed: win.updateGraphTrace(Math.min(
                    win.graphDomain,
                    (win.graphTraceX === null ? 0 : win.graphTraceX)
                        + win.graphDomain / 25))
                Rectangle { anchors.fill: parent; color: "transparent"
                            border.color: Theme.focusRing; border.width: 1
                            visible: graphCanvas.activeFocus
                                     && !win.graphExporting }
                // Repaint when the note, angle mode or domain changes
                // while the sheet is up (sampling stays backend-side).
                property string repaintKey: graphSheet.shown
                    ? notesEdit.text + "|" + win.degrees + "|"
                      + win.graphDomain + "|" + Theme.dark : ""
                onRepaintKeyChanged: requestPaint()
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    if (!graphSheet.shown) return
                    var g = win.graphData()
                    var W = width, H = height
                    var xmin = g.xmin, xmax = g.xmax
                    var ymin = g.ymin, ymax = g.ymax
                    function px(x) { return (x - xmin) / (xmax - xmin) * W }
                    function py(y) { return H - (y - ymin) / (ymax - ymin) * H }
                    function niceStep(range) {
                        var steps = [0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2,
                                     5, 10, 20, 50, 100, 200, 500, 1000]
                        for (var i = 0; i < steps.length; ++i)
                            if (range / steps[i] <= 10) return steps[i]
                        return 2000
                    }
                    var grid = Theme.dark ? "rgba(255,255,255,0.10)"
                                          : "rgba(0,0,0,0.08)"
                    var axis = Theme.dark ? "rgba(255,255,255,0.45)"
                                          : "rgba(0,0,0,0.40)"
                    var label = Theme.dark ? "rgba(255,255,255,0.78)"
                                           : "rgba(0,0,0,0.72)"
                    ctx.font = Theme.caption + "px " + Theme.font
                    ctx.lineWidth = 1
                    var sx = niceStep(xmax - xmin), sy = niceStep(ymax - ymin)
                    ctx.strokeStyle = grid; ctx.fillStyle = label
                    for (var gx = Math.ceil(xmin / sx) * sx; gx <= xmax; gx += sx) {
                        ctx.beginPath(); ctx.moveTo(px(gx), 0)
                        ctx.lineTo(px(gx), H); ctx.stroke()
                        if (Math.abs(gx) > 1e-9)
                            ctx.fillText(String(Math.round(gx * 100) / 100),
                                         px(gx) + 3, H - 4)
                    }
                    for (var gy = Math.ceil(ymin / sy) * sy; gy <= ymax; gy += sy) {
                        ctx.beginPath(); ctx.moveTo(0, py(gy))
                        ctx.lineTo(W, py(gy)); ctx.stroke()
                        if (Math.abs(gy) > 1e-9 && py(gy) > 12)
                            ctx.fillText(String(Math.round(gy * 100) / 100),
                                         4, py(gy) - 3)
                    }
                    ctx.strokeStyle = axis
                    if (xmin < 0 && xmax > 0) {
                        ctx.beginPath(); ctx.moveTo(px(0), 0)
                        ctx.lineTo(px(0), H); ctx.stroke()
                    }
                    if (ymin < 0 && ymax > 0) {
                        ctx.beginPath(); ctx.moveTo(0, py(0))
                        ctx.lineTo(W, py(0)); ctx.stroke()
                    }
                    ctx.save()
                    ctx.beginPath(); ctx.rect(0, 0, W, H); ctx.clip()
                    for (var s = 0; s < g.series.length; ++s) {
                        ctx.strokeStyle = win.graphColors[s % 6]
                        ctx.lineWidth = 2
                        ctx.beginPath()
                        var pts = g.series[s].points
                        for (var i = 0; i < pts.length; ++i) {
                            if (pts[i].brk) ctx.moveTo(px(pts[i].x), py(pts[i].y))
                            else ctx.lineTo(px(pts[i].x), py(pts[i].y))
                        }
                        ctx.stroke()
                    }
                    // Trace (hover or arrow keys): rule + dot/series.
                    if (win.graphTraceX !== null) {
                        var hx = win.graphTraceX
                        ctx.strokeStyle = axis; ctx.lineWidth = 1
                        ctx.beginPath(); ctx.moveTo(px(hx), 0)
                        ctx.lineTo(px(hx), H); ctx.stroke()
                        for (var s2 = 0; s2 < g.series.length; ++s2) {
                            var near = win.nearestPoint(g.series[s2], hx)
                            if (!near) continue
                            ctx.fillStyle = win.graphColors[s2 % 6]
                            ctx.beginPath()
                            ctx.arc(px(near.x), py(near.y), 3.5, 0, 2 * Math.PI)
                            ctx.fill()
                        }
                    }
                    ctx.restore()
                }
                MouseArea { id: graphHover; anchors.fill: parent
                            hoverEnabled: true
                    onPositionChanged: {
                        var g = win.graphData()
                        win.updateGraphTrace(
                            g.xmin + mouseX / width * (g.xmax - g.xmin))
                    } } }
            // Legend: colour dot + the real equation from the note.
            Flow { width: parent.width; spacing: 14
                Repeater { model: graphSheet.shown
                                      ? win.graphData().series : []
                    Row { required property var modelData
                          required property int index
                          spacing: 6
                        Rectangle { width: 9; height: 9; radius: 4.5
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: win.graphColors[parent.index % 6] }
                        Text { textFormat: Text.PlainText; width: Math.min(implicitWidth,
                                               graphCol.width - 15)
                               elide: Text.ElideRight
                               text: parent.modelData.label + " = "
                                     + parent.modelData.expr
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.callout } } } }
            } }
            Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                   text: win.graphSaveStatus.length > 0
                         ? win.graphSaveStatus
                         : win.graphReadout.length > 0 ? win.graphReadout
                       : graphSheet.shown && win.graphData().truncated
                         ? qsTr("Showing the first 6 graph lines of %1.")
                               .arg(win.graphData().total)
                         : qsTr("Hover the graph, or tab to it and use the arrow keys, to trace values.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout }
            Row { width: parent.width; spacing: 8
                Text { textFormat: Text.PlainText; id: xRangeLabel; anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("x range"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.callout }
                Row { id: domainRow; spacing: 8
                    anchors.verticalCenter: parent.verticalCenter
                Repeater { model: [5, 10, 20]
                    CapsuleBtn { required property int modelData; checkable: true
                        returnFocus: false
                        label: "−" + modelData + " … " + modelData
                        selected: win.graphDomain === modelData
                        onTapped: win.graphDomain = modelData } } }
                Item { width: Math.max(0, parent.width - xRangeLabel.width
                           - domainRow.width - savePngBtn.width
                           - graphDoneBtn.width - 32); height: 1 }
                GlassButton { id: savePngBtn; label: qsTr("Save PNG")
                              onClicked: win.saveGraphPng() }
                GlassButton { id: graphDoneBtn; label: qsTr("Done"); primary: true
                              onClicked: graphSheet.close() } } } }
    function nearestPoint(seriesData, hx) {
        var pts = seriesData.points, best = null, bestD = 1e18
        for (var i = 0; i < pts.length; ++i) {
            var d = Math.abs(pts[i].x - hx)
            if (d < bestD) { bestD = d; best = pts[i] }
        }
        return best
    }
    GlassContextMenu {
        id: modeMenu
        onDismissed: { win.menuOpen = false; win.returnFocus() }
        onTriggered: (index, id) => {
            win.menuOpen = false
            if (id === "rpn") {
                if (win.mode === "programmer") { win.returnFocus(); return }
                win.rpn = !win.rpn
                win.savePrefs()
                // mac RPN lives in Basic AND Scientific; only pull
                // out of modes that have no RPN keypad.
                if (win.rpn && win.mode !== "basic"
                        && win.mode !== "scientific") win.setMode("basic")
                else win.returnFocus()
            } else if (id === "tape") { win.toggleTape()
                                         win.returnFocus() }
            else if (id === "separators") {
                win.showSeparators = !win.showSeparators; win.savePrefs()
                win.returnFocus()
            } else win.setMode(id)
        }
    }

    // ================= keyboard =================
    // F1 batch927: shared calc-key handler. Focused buttons/rows/
    // bit-strip forward unhandled calc keys here, so typing never
    // dies after a click/Tab away from the keypad. Space/Return on
    // a focused control still activate that control (their own
    // handlers run; calcKey ignores Space, and Return only when
    // the caller is keyCatcher itself -- see guard below).
    function calcKey(event, fromCatcher) {
            if (win.mode === "convert" || win.mode === "notes") return false
            if (event.key === Qt.Key_Space || event.key === Qt.Key_Tab
                    || event.key === Qt.Key_Backtab) return false
            // Return/Enter/Escape belong to the focused control
            // unless keyCatcher itself holds focus.
            if (!fromCatcher && (event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter
                    || event.key === Qt.Key_Escape)) return false
            var ctrl = (event.modifiers & Qt.ControlModifier)
                       || (event.modifiers & Qt.MetaModifier)
            if (ctrl && event.key === Qt.Key_C) { win.copyDisplay(); event.accepted = true; return true }
            if (ctrl && event.key === Qt.Key_V && win.mode === "programmer") {
                // Paste a number in the current base (0x… in hex);
                // anything outside the base is refused, not mangled.
                var pt = Calc.clipboardText().trim().replace(/[,\s_]/g, "")
                if (win.progBase === 16 && /^0[xX]/.test(pt)) pt = pt.substring(2)
                var negP = pt.startsWith("-"); if (negP) pt = pt.substring(1)
                var okP = pt.length > 0
                for (var pi = 0; pi < pt.length; ++pi)
                    if (parseInt(pt.charAt(pi), 16) >= win.progBase
                            || isNaN(parseInt(pt.charAt(pi), 16))) okP = false
                var maxPaste = win.progBase === 16 ? 8 : win.progBase === 10 ? 10 : 11
                if (okP && pt.length > maxPaste) { okP = false
                    win.errorText = qsTr("paste exceeds %1 digits for this base").arg(maxPaste) }
                if (okP) { win.progEntry = (negP ? "-" : "") + pt.toUpperCase()
                           win.progFresh = false; win.progSetFromEntry()
                           win.errorText = "" }
                event.accepted = true; return true }
            if (ctrl && event.key === Qt.Key_V && win.mode !== "programmer") {
                var t = Calc.clipboardText()
                    .replace(/×/g, "*").replace(/÷/g, "/")
                    .replace(/−/g, "-").replace(/,/g, "")
                    .replace(/[^0-9.+\-*/()^%!a-zA-Z π]/g, "")
                if (t.length) win.insertText(t, true)
                event.accepted = true; return true }
            if (ctrl && event.key === Qt.Key_1) { win.setMode("basic"); event.accepted = true; return true }
            if (ctrl && event.key === Qt.Key_2) { win.setMode("scientific"); event.accepted = true; return true }
            if (ctrl && event.key === Qt.Key_3) { win.setMode("programmer"); event.accepted = true; return true }
            if (ctrl && event.key === Qt.Key_4) { win.setMode("convert"); event.accepted = true; return true }
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                win.press(win.rpn && win.mode !== "programmer" ? "enter" : "eq")
                event.accepted = true; return true }
            if (event.key === Qt.Key_Equal) { win.press(win.rpn ? "enter" : "eq"); event.accepted = true; return true }
            if (event.key === Qt.Key_Backspace) { win.press("back"); event.accepted = true; return true }
            if (event.key === Qt.Key_Escape) {
                if (win.menuOpen) modeMenu.close(); else win.press("ac")
                event.accepted = true; return true }
            var txt = event.text
            if (win.mode === "programmer" && txt.length === 1
                    && /[0-9a-fA-F]/.test(txt)) {
                win.press(txt.toUpperCase()); event.accepted = true; return true }
            if (txt.length === 1 && "0123456789.+-*/()^%!".indexOf(txt) >= 0) {
                win.press(txt === "*" ? "×" : txt === "/" ? "÷" : txt)
                event.accepted = true; return true }
            if (txt.length === 1 && /[a-zA-Z]/.test(txt) && win.mode !== "programmer") {
                if (win.rpn) { if (txt.toLowerCase() === "e") win.press("e") }
                else win.insertText(txt.toLowerCase(), false)
                event.accepted = true; return true }
            return false
    }
    Item {
        id: keyCatcher; anchors.fill: parent
        focus: win.mode !== "convert" && win.mode !== "notes"
        Keys.onPressed: function(event) { win.calcKey(event, true) }
    }
    Shortcut { sequence: "Ctrl+1"; onActivated: win.setMode("basic") }
    Shortcut { sequence: "Ctrl+2"; onActivated: win.setMode("scientific") }
    Shortcut { sequence: "Ctrl+3"; onActivated: win.setMode("programmer") }
    Shortcut { sequence: "Ctrl+4"; onActivated: win.setMode("convert") }
    Shortcut { sequence: "Ctrl+T"; onActivated: win.toggleTape() }
    Shortcut { sequence: "Ctrl+Shift+C"
               onActivated: win.mode === "convert"
                   ? Calc.copyText(win.convertResult) : win.copyDisplay() }
}
