import QtQuick
import QtQuick.Window
import QtQuick.Dialogs
import GlassUI
import GlassTranslate
// Translate — Tahoe grammar: transparent unified toolbar, section
// tabs (Translate / Tools / Practice / Dictionary) always visible
// under it, searchable language dropdowns around a swap disc,
// source/target panes as grouped inset cards, floating glass
// history / favourites sidebar. English / Hindi / Marathi use the
// bundled offline dictionary (word and phrase lookup, honestly
// labelled: not sentence machine translation) and never touch the
// network; every other language — and Detect language, and an
// explicit full-sentence request — is translated by the online
// service and labelled online, because the text leaves the device.
// Image OCR and dictation stay on-device system tools. The
// dictionary browser searches every stored entry by English,
// Hindi, Marathi or romanisation.
// Original design.
GlassWindow {
    id: win
    width: 1080; height: 690; minimumWidth: 820; minimumHeight: 540; visible: true; title: qsTr("Translate")
    appId: "org.glassos.Translate"; appName: qsTr("Translate")
    // Clear History already has its destructive GlassDialog confirm
    // (clearDialog below); no second surface is forced.
    // No backend, no menu row: a greyed dead item is an invented
    // control (jo hai wahi). Translate Image / Dictate / Listen
    // rows exist only when their backend does — same rule the
    // pane buttons already follow. Stop Speaking only while
    // actually speaking.
    function buildAppMenus() {
        var menus = [
        { title: qsTr("File"), items: [
            { label: qsTr("History"), action: "app:history" },
            { label: qsTr("Favourites"), action: "app:favourites" },
            { sep: true },
            { label: qsTr("Import Text…"), action: "app:import-text" },
            { label: qsTr("Import Glossary…"), action: "app:import-glossary" },
            { sep: true },
            { label: qsTr("Export History…"), action: "app:export-history" },
            { label: qsTr("Export Favourites…"), action: "app:export-favourites" },
            { label: qsTr("Export Glossary…"), action: "app:export-glossary" },
            { label: qsTr("Clear History…"), action: "app:clear-history" },
            { label: qsTr("Undo Clear"), action: "app:undo-clear" },
            { label: qsTr("Import History…"), action: "app:import-history" },
            { label: qsTr("Import Favourites…"), action: "app:import-favourites" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" },
            { sep: true },
            { label: qsTr("Copy Translation"), action: "app:copy-translation" },
            { label: qsTr("Copy Both"), action: "app:copy-both" },
            { label: qsTr("Favourite Translation"), action: "app:favourite" },
            { label: qsTr("Clear Input"), action: "app:clear-input" },
            { sep: true },
            { label: Translator.clipboardWatch
                         ? qsTr("Stop Watching Clipboard")
                         : qsTr("Watch Clipboard"),
              action: "app:clipboard-watch" } ] },
        { title: qsTr("View"), items: [
            { label: qsTr("Swap Languages"), action: "app:swap" },
            { sep: true },
            { label: qsTr("Flashcards from Favourites"),
              action: "app:flashcards" },
            { label: qsTr("Quiz Hindi to English"),
              action: "app:quiz-hi" },
            { label: qsTr("Quiz Marathi to English"),
              action: "app:quiz-mr" },
            { label: qsTr("Practice"), action: "app:practice" },
            { label: qsTr("Dictionary"), action: "app:dictionary" },
            { label: qsTr("My Glossary"), action: "app:glossary" },
            { sep: true },
            { label: qsTr("Larger Pane Text"), action: "app:font-bigger" },
            { label: qsTr("Smaller Pane Text"), action: "app:font-smaller" },
            { label: qsTr("Word of the Day"), action: "app:word-day" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Translate"), action: "app:about" } ] } ]
        if (Translator.ocrAvailable)
            menus[0].items.splice(3, 0,
                { label: qsTr("Translate Image…"),
                  action: "app:from-image" })
        if (Translator.dictationAvailable
                || Translator.dictationState !== "idle")
            menus[1].items.splice(3, 0, { sep: true },
                { label: qsTr("Dictate"), action: "app:dictate" })
        if (Translator.speechAvailable) {
            var listen = [{ sep: true },
                { label: qsTr("Listen to Source"),
                  action: "app:listen-source" },
                { label: qsTr("Listen to Translation"),
                  action: "app:listen-target" }]
            if (Translator.speaking)
                listen.push({ label: qsTr("Stop Speaking"),
                              action: "app:stop-speaking" })
            for (var i = listen.length - 1; i >= 0; --i)
                menus[2].items.splice(1, 0, listen[i])
        }
        return menus
    }
    appMenus: win.buildAppMenus()
    onMenuAction: actionId => {
        if (actionId === "history") { win.sideTab = "history"; win.sideOpen = true }
        else if (actionId === "favourites") { win.sideTab = "favourites"; win.sideOpen = true }
        else if (actionId === "clear-history"
                 && Translator.history.length > 0) clearDialog.open()
        else if (actionId === "from-image") imageDialog.open()
        else if (actionId === "dictate") win.dictate()
        else if (actionId === "swap") win.swap()
        else if (actionId === "listen-source") win.listenSource()
        else if (actionId === "listen-target") win.listenTarget()
        else if (actionId === "stop-speaking") Translator.stopSpeaking()
        else if (actionId === "copy-translation") win.copyResult()
        else if (actionId === "copy-both") win.copyBoth()
        else if (actionId === "favourite") win.toggleFav()
        else if (actionId === "clear-input") win.clearInput()
        else if (actionId === "import-text") win.openImport("text")
        else if (actionId === "import-glossary") win.openImport("glossary")
        else if (actionId === "export-history")
            win.openExport(Translator.exportList("history"),
                           "translate-history.txt")
        else if (actionId === "export-favourites")
            win.openExport(Translator.exportList("favourites"),
                           "translate-favourites.txt")
        else if (actionId === "export-glossary")
            win.openExport(Translator.exportGlossary(),
                           "translate-glossary.tsv")
        else if (actionId === "clipboard-watch")
            Translator.setClipboardWatch(!Translator.clipboardWatch)
        else if (actionId === "flashcards") win.startFlashcards()
        else if (actionId === "quiz-hi") win.startQuiz("hi")
        else if (actionId === "quiz-mr") win.startQuiz("mr")
        else if (actionId === "practice") { win.section = "practice"; win.focusSection() }
        else if (actionId === "dictionary") { win.section = "dictionary"; win.focusSection() }
        else if (actionId === "glossary") { win.section = "dictionary"
            glossEn.forceActiveFocus() }
        else if (actionId === "undo-clear") Translator.undoClear()
        else if (actionId === "import-history") win.openImport("history")
        else if (actionId === "import-favourites") win.openImport("favourites")
        else if (actionId === "font-bigger")
            Translator.setPaneFontSize(Translator.paneFontSize + 2)
        else if (actionId === "font-smaller")
            Translator.setPaneFontSize(Translator.paneFontSize - 2)
        else if (actionId === "word-day") win.loadEntry(win.wordDay)
    }
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        // Reopen with the language pair last used (persisted in
        // the backend); screenshot seed keeps en->hi below.
        win.fromLang = Translator.savedFromLang
        win.toLang = Translator.savedToLang
        if (Translator.screenshotDemo()) {
            win.fromLang = "en"; win.toLang = "hi"
            input.text = "Good morning friend, thank you very much" }
        // Cursor blink starves grabToImage in offscreen screenshot QA.
        win.wordDay = Translator.wordOfDay()
        if (!Translator.screenshotMode()) input.forceActiveFocus()
    }

    property string fromLang: "en"
    property string toLang: "hi"
    property string result: ""
    property string resultRich: ""
    property string roman: ""
    property int known: 0
    property int total: 0
    property int derived: 0 // matched via root word (books -> book)
    property var suggestions: []
    property var unknownFixes: [] // [{source, word, gloss}] did-you-mean
    property var dictResults: [] // dictionary browser rows
    property var wordBreakdown: [] // per-word source->target rows
    property var numberWords: [] // spoken forms of digit tokens
    property string sourceRoman: "" // romanisation of the source
    property string detectedLang: "" // heuristic guess, offered only
    property int detectedConfidence: 0 // 0-100, evidence share
    property var example: ({}) // stored example for a single word
    property string pendingExport: "" // text awaiting a save dialog
    property string importMode: "text" // "text" or "glossary"
    property var flashQueue: [] // due-first favourites for review
    property int flashIndex: 0
    property bool flashRevealed: false
    property bool flashActive: false
    property string sideFilter: "" // history/favourites search
    property string dictQuery: ""
    property string sideTab: "history"
    property bool sideOpen: false
    // Single-screen grammar (mac Translate): language bar +
    // panes are the screen. Secondary sections show one at a
    // time under the picker, never as one long stacked scroll.
    property string section: "translate"
    property bool copied: false
    property var alsoOther: ({}) // translation in the third language
    property var unknowns: [] // deduplicated unknown words + counts
    property var wordDay: ({}) // deterministic word of the day
    property var practice: ({}) // shuffled entry for practice
    property var grammar: ({}) // stored verb/adjective forms, 1 word
    property var negation: ({}) // negation markers + target words
    property var antonym: ({}) // stored antonym pair, 1 word
    property var synonyms: [] // stored synonym group, 1 word
    property var quiz: ({}) // reverse quiz question (stored entry)
    property string quizLang: "hi"
    property int quizScore: 0
    property int quizTotal: 0
    property int quizPicked: -1 // -1 until an option is tapped
    property string importReport: "" // last glossary import result
    property real swapRot: 0 // swap disc spins a half-turn per swap
    // True when both sides are in the bundled offline dictionary.
    readonly property bool offlinePair:
        Translator.isOfflineLang(win.fromLang)
        && Translator.isOfflineLang(win.toLang)
    property bool onlineResult: false // result came from online service
    property string onlineDetected: "" // detected source (auto mode)
    property string onlineError: ""
    property string onlineRequestText: "" // F1: text the in-flight online request was for
    property var sideMenuEntry: ({})
    property string liveMessage: "" // F8: AT live-region text
    readonly property bool canSwap: { var f = win.fromLang === "auto" ? win.onlineDetected : win.fromLang; return f.length > 0 && f !== win.toLang }
    readonly property bool textFieldFocused: input.activeFocus || glossEn.activeFocus || glossHi.activeFocus || glossMr.activeFocus || dictField.activeFocus || sideFilterField.activeFocus
    readonly property bool sideOverlay: win.sideOpen && win.width < 1116
    function announce(msg) { win.liveMessage = ""; win.liveMessage = msg }
    function isRtlLang(code) { return ["ar","he","fa","ur","ps","sd","yi","dv","ckb"].indexOf(code) >= 0 }
    function arrow() { return Qt.application.layoutDirection === Qt.RightToLeft ? "\u2190" : "\u2192" }
    function focusSection() { Qt.callLater(function() {
        if (win.section === "translate") input.forceActiveFocus()
        else if (win.section === "dictionary") dictField.forceActiveFocus()
        else if (win.section === "tools") toolsImportBtn.forceActiveFocus()
        else if (win.flashActive) flashRevealBtn.forceActiveFocus()
        else shuffleBtn.forceActiveFocus() }) }
    function closeSidebar() { win.sideOpen = false; win.focusSection() }
    function langName(code) { return Translator.languageName(code) }
    function langLabel(code) {
        if (code === "auto") return qsTr("Detect language")
        var nat = Translator.languageNative(code)
        var name = Translator.languageName(code)
        return nat.length > 0 && nat !== name
            ? name + " · " + nat : name
    }
    // Pill label (batch779 F3): Detect admits the detected
    // language once known, like the pane title already did.
    function langButtonLabel(code) {
        if (code === "auto" && win.onlineDetected.length > 0)
            return qsTr("Detect language · %1")
                .arg(win.langName(win.onlineDetected))
        return win.langLabel(code)
    }
    function closeOtherPicker(side) {
        if (side !== "from" && fromPicker.shown) fromPicker.close()
        if (side !== "to" && toPicker.shown) toPicker.close()
    }
    // Chip pair/fix arrow follows reading direction (batch789 F8).
    function chipArrow() {
        return Qt.application.layoutDirection === Qt.RightToLeft
            ? " \u2190 " : " \u2192 "
    }
    function esc(t) {
        return String(t).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
    }
    function run() {
        if (!win.offlinePair) { win.runOnline(); return }
        win.onlineResult = false; win.onlineError = ""
        Translator.cancelOnline()
        var r = Translator.translateEx(input.text, win.fromLang, win.toLang)
        win.result = r.result; win.roman = r.roman
        win.sourceRoman = r.sourceRoman || ""
        win.wordBreakdown = r.words || []
        win.numberWords = r.numberWords || []
        var det = Translator.detectLanguage(input.text)
        win.detectedLang = det.confident ? det.lang : ""
        win.detectedConfidence = det.confidence || 0
        var trimmed = input.text.trim()
        win.example = trimmed.length > 0 && trimmed.indexOf(" ") < 0
            ? Translator.exampleFor(trimmed) : ({})
        // Stored grammar forms for a single English word (verb
        // table first, then adjective comparative/superlative).
        win.grammar = ({})
        if (win.fromLang === "en" && trimmed.length > 0
                && trimmed.indexOf(" ") < 0) {
            var vf = Translator.verbForms(trimmed)
            if (vf.known) win.grammar = vf
            else {
                var af = Translator.adjectiveForms(trimmed)
                if (af.known) win.grammar = af
            }
        }
        win.negation = Translator.negationInfo(input.text,
                                               win.fromLang,
                                               win.toLang)
        // Stored antonym pair + synonym group for one English
        // word; unlisted words show nothing, never a guess.
        win.antonym = ({})
        win.synonyms = []
        if (win.fromLang === "en" && trimmed.length > 0
                && trimmed.indexOf(" ") < 0) {
            var ant = Translator.antonymFor(trimmed)
            if (ant.known) win.antonym = ant
            win.synonyms = Translator.synonymsFor(trimmed)
        }
        var all = Translator.translateAll(input.text, win.fromLang)
        win.alsoOther = ({})
        for (var a = 0; a < all.length; ++a)
            if (all[a].lang !== win.toLang) win.alsoOther = all[a]
        win.unknowns = Translator.unknownWords(input.text,
                                               win.fromLang)
        win.known = r.known; win.total = r.total
        win.derived = r.derived || 0
        var parts = []
        for (var i = 0; i < r.words.length; ++i) {
            var w = r.words[i]
            parts.push(!w.known
                // dangerText, not raw #e5484d (3.9:1 on the
                // light body as small text).
                ? "<font color=\"" + Theme.dangerText + "\"><u>"
                  + win.esc(w.target) + "</u></font>"
                : w.derived
                ? "<u>" + win.esc(w.target) + "</u>"
                : win.esc(w.target))
        }
        win.resultRich = parts.join(" ")
        // Did-you-mean fixes for unknown words (dictionary entries
        // only, offered as chips — never applied automatically).
        var fixes = [], seenFix = {}
        for (var j = 0; j < r.words.length && fixes.length < 6; ++j) {
            var uw = r.words[j]
            if (uw.known || !uw.suggestions) continue
            var core = win.stripCore(uw.source).toLowerCase()
            if (seenFix[core]) continue
            seenFix[core] = true
            for (var k = 0; k < uw.suggestions.length
                 && fixes.length < 6; ++k)
                fixes.push({ source: uw.source,
                             word: uw.suggestions[k].word,
                             gloss: uw.suggestions[k].gloss })
        }
        win.unknownFixes = fixes
        var words = input.text.trim().split(/\s+/)
        var last = words.length ? words[words.length - 1] : ""
        var sug = last.length >= 2 && !input.text.endsWith(" ")
            ? Translator.suggest(last, win.fromLang) : []
        win.suggestions = sug.filter(function(x) {
            return x.word.toLowerCase() !== last.toLowerCase() })
        if (input.text.trim().length > 0 && win.known > 0) historyTimer.restart()
    }
    // Online pair (or Detect language): debounce, then ask the
    // service. The result is labelled online in the target pane;
    // a failure says so and keeps no invented result.
    function runOnline() {
        Translator.cancelOnline() // edited text: in-flight reply is stale
        win.onlineResult = false
        win.result = ""; win.resultRich = ""; win.roman = ""
        win.sourceRoman = ""; win.wordBreakdown = []
        win.numberWords = []; win.suggestions = []
        win.unknownFixes = []; win.unknowns = []
        win.alsoOther = ({}); win.example = ({}); win.grammar = ({})
        win.antonym = ({}); win.synonyms = []; win.negation = ({})
        win.known = 0; win.total = 0; win.derived = 0
        win.detectedLang = ""; win.onlineDetected = ""
        if (input.text.trim().length === 0) {
            win.onlineError = ""; Translator.cancelOnline(); return
        }
        onlineTimer.restart()
    }
    // Explicit full-sentence online translation of an offline
    // pair (the dictionary result stays until this returns).
    function translateOnlineNow() {
        if (input.text.trim().length === 0) return
        win.onlineError = ""
        win.onlineRequestText = input.text
        Translator.translateOnline(input.text, win.fromLang,
                                   win.toLang)
    }
    function stripCore(t) {
        return String(t).replace(/^["'(]+/, "").replace(/[.,!?;:"']+$/, "")
    }
    // Replace the first token whose core matches the mistyped word,
    // keeping its edge punctuation and initial capital.
    function applyFix(source, word) {
        var core = win.stripCore(source).toLowerCase()
        var parts = input.text.split(/(\s+)/)
        for (var i = 0; i < parts.length; ++i) {
            if (win.stripCore(parts[i]).toLowerCase() !== core) continue
            var at = parts[i].toLowerCase().indexOf(core)
            var replacement = word
            if (at >= 0 && parts[i].charAt(at) !== parts[i].charAt(at).toLowerCase())
                replacement = word.charAt(0).toUpperCase() + word.slice(1)
            parts[i] = at >= 0
                ? parts[i].slice(0, at) + replacement
                  + parts[i].slice(at + core.length)
                : replacement
            break
        }
        input.text = parts.join("")
        win.run(); input.forceActiveFocus()
    }
    function fadeResult() {
        if (Theme.reduceMotion) return
        resultPane.opacity = 0.3; resultFade.restart()
    }
    function setFrom(code) {
        if (code === win.toLang)
            win.toLang = win.fromLang === "auto"
                ? (win.onlineDetected.length > 0
                   && win.onlineDetected !== code
                   ? win.onlineDetected : "en")
                : win.fromLang
        win.fromLang = code; win.persistPair(); win.run(); win.fadeResult()
    }
    function setTo(code) {
        if (code === win.fromLang) win.fromLang = win.toLang
        win.toLang = code; win.persistPair(); win.run(); win.fadeResult()
    }
    function swap() {
        // Detect-language has nothing to swap into until the
        // service has actually detected a language.
        var from = win.fromLang === "auto" ? win.onlineDetected
                                           : win.fromLang
        if (from.length === 0 || from === win.toLang) return
        win.swapRot += 180
        win.fromLang = win.toLang; win.toLang = from
        win.persistPair()
        if (win.result.length > 0)
            input.text = win.result.replace(/\[\?([^\]]+)\]/g, "$1")
        win.run(); input.forceActiveFocus()
    }
    function isFav(source) {
        var favs = Translator.favourites
        for (var i = 0; i < favs.length; ++i)
            if (favs[i].source === source && favs[i].from === win.fromLang
                && favs[i].to === win.toLang) return true
        return false
    }
    // Listen toggles: tapping the speaking pane stops it; tapping
    // the other pane replaces the utterance. The backend owns the
    // speech process, so speaking/speakingSide are the real state.
    function listenSource() {
        if (Translator.speaking && Translator.speakingSide === "source")
            Translator.stopSpeaking()
        else
            Translator.speak(input.text, win.fromLang, "source")
    }
    function listenTarget() {
        if (Translator.speaking && Translator.speakingSide === "target")
            Translator.stopSpeaking()
        else
            Translator.speak(win.result, win.toLang, "target")
    }
    // Dictation toggle: idle starts recording in the source
    // language, recording stops and transcribes, transcribing
    // cancels. The backend owns the recorder/recogniser
    // processes, so dictationState is the real state; a missing
    // recorder, recogniser or model lands in the error line.
    function dictate() {
        if (Translator.dictationState === "recording")
            Translator.stopDictation()
        else if (Translator.dictationState === "transcribing")
            Translator.cancelDictation()
        else
            Translator.startDictation(win.fromLang)
    }
    function restore(entry) {
        win.section = "translate"
        win.fromLang = entry.from; win.toLang = entry.to
        win.persistPair()
        input.text = entry.source; win.run(); input.forceActiveFocus()
    }
    function persistPair() {
        Translator.setLanguagePair(win.fromLang, win.toLang)
    }
    function copyResult() {
        if (win.result.length === 0) return
        Translator.copyText(win.result)
        win.copied = true; copiedTimer.restart(); win.announce(qsTr("Copied"))
    }
    function copyBoth() {
        var block = Translator.shareText(input.text.trim(), win.result,
                                         win.fromLang, win.toLang,
                                         win.roman)
        if (block.length > 0) Translator.copyText(block)
    }
    function toggleFav() {
        if (input.text.trim().length === 0
                || (win.known === 0 && !win.onlineResult)) return
        Translator.toggleFavourite(input.text.trim(), win.result,
                                   win.fromLang, win.toLang)
    }
    function openImport(mode) {
        win.importMode = mode; importDialog.open()
    }
    function openExport(content, name) {
        if (content.length === 0) return
        win.pendingExport = content
        exportDialog.currentFile = name
        exportDialog.open()
    }
    function startFlashcards() {
        win.section = "practice"
        win.flashQueue = Translator.flashcardQueue()
        win.flashIndex = 0; win.flashRevealed = false
        win.flashActive = win.flashQueue.length > 0
        Qt.callLater(function() { if (win.flashActive) flashRevealBtn.forceActiveFocus(); else shuffleBtn.forceActiveFocus() })
    }
    function gradeFlash(known) {
        if (win.flashIndex >= win.flashQueue.length) return
        var card = win.flashQueue[win.flashIndex]
        Translator.gradeFlashcard(card.source, card.from, card.to, known)
        win.flashIndex += 1; win.flashRevealed = false
        if (win.flashIndex >= win.flashQueue.length)
            win.flashActive = false
        Qt.callLater(function() { if (win.flashActive) flashRevealBtn.forceActiveFocus(); else shuffleBtn.forceActiveFocus() })
    }
    function clearInput() {
        input.text = ""; win.run(); input.forceActiveFocus()
    }
    function loadEntry(entry) {
        if (!entry || !entry.en) return
        win.section = "translate"
        win.fromLang = "en"
        if (win.toLang === "en") win.toLang = "hi"
        win.persistPair()
        input.text = entry.en; win.run(); input.forceActiveFocus()
    }
    function gradeFlashQuality(quality) {
        if (win.flashIndex >= win.flashQueue.length) return
        var card = win.flashQueue[win.flashIndex]
        Translator.gradeFlashcardQuality(card.source, card.from,
                                         card.to, quality)
        win.flashIndex += 1; win.flashRevealed = false
        if (win.flashIndex >= win.flashQueue.length)
            win.flashActive = false
        Qt.callLater(function() { if (win.flashActive) flashRevealBtn.forceActiveFocus(); else shuffleBtn.forceActiveFocus() })
    }
    // Reverse quiz: the prompt is a stored Hindi/Marathi
    // gloss, the options are stored English headwords with
    // exactly one right answer (backend quizQuestion).
    function startQuiz(lang) {
        win.section = "practice"
        win.quizLang = lang
        win.quizScore = 0; win.quizTotal = 0
        win.nextQuiz()
        Qt.callLater(function() { quizEndBtn.forceActiveFocus() })
    }
    function nextQuiz() {
        win.quiz = Translator.quizQuestion(
            Date.now() + win.quizTotal * 7919, win.quizLang)
        win.quizPicked = -1
    }
    function pickQuiz(index) {
        if (win.quizPicked >= 0 || win.quiz.answer === undefined)
            return
        win.quizPicked = index
        win.quizTotal += 1
        if (index === win.quiz.answer) win.quizScore += 1
        win.announce(index === win.quiz.answer ? qsTr("Correct") : qsTr("Not this one"))
        Qt.callLater(function() { quizNextBtn.forceActiveFocus() })
    }
    // Sidebar rows with their original index, so removing a
    // filtered row removes the right entry.
    function filteredSide() {
        // Backend search keeps origIndex, so removing a filtered
        // row still removes the right entry.
        return Translator.searchList(win.sideTab, win.sideFilter)
    }
    Timer { id: historyTimer; interval: 1400
            onTriggered: Translator.recordHistory(input.text.trim(), win.result,
                                                 win.fromLang, win.toLang) }
    Timer { id: copiedTimer; interval: 1600; onTriggered: win.copied = false }
    Timer { id: onlineTimer; interval: 650
            onTriggered: { win.onlineRequestText = input.text
                Translator.translateOnline(
                input.text, win.fromLang, win.toLang) } }
    Connections {
        target: Translator
        function onOnlineFinished(result, detected, from, to) {
            // Stale reply for a pair the user already left.
            if (from !== win.fromLang || to !== win.toLang) return
            if (input.text !== win.onlineRequestText) return // F1 stale for edited text
            win.onlineResult = true; win.onlineError = ""
            win.onlineDetected = detected
            win.result = result; win.resultRich = win.esc(result)
            win.roman = ""
            win.announce(qsTr("Translation arrived: %1").arg(result))
            if (input.text.trim().length > 0) historyTimer.restart()
        }
        function onOnlineFailed(message, from, to) {
            if (from !== win.fromLang || to !== win.toLang) return
            if (input.text !== win.onlineRequestText) return // F1 stale failure must not wipe edited text
            win.onlineResult = false; win.onlineError = message
            win.announce(message)
            if (!win.offlinePair) { win.result = ""; win.resultRich = "" }
        }
    }

    component Chip: Rectangle {
        id: chip
        property string label: ""; property string sub: ""
        // Copy chips confirm in place (batch789 F7), reusing the
        // pane Copy -> Copied grammar and its 1600ms dwell.
        property bool copyChip: false
        signal tapped()
        signal contextRequested(real x, real y)
        // maxWidth: 280 overflowed the 204px pane interior at
        // the 820 minimum; pane Flow passes its own width.
        property real maxWidth: 280
        readonly property bool _isChip: true
        readonly property bool _hasLabel: chip.label.trim().length > 0
        // F1: a chip is live only when it and every ancestor are
        // visible+enabled (section switch, cleared input, model
        // churn hide Flows without touching the chip itself).
        property bool _ancestorLive: true
        readonly property bool _live: chip.enabled && chip.visible
            && chip._hasLabel && chip._ancestorLive
        property bool _spaceHeld: false
        property bool _copied: false
        property double _lastTapMs: 0
        property string _typeBuffer: ""
        property var _connected: []
        readonly property bool _rtl:
            Qt.application.layoutDirection === Qt.RightToLeft
        readonly property bool _focused: chip.activeFocus && chip._live
                                         && Theme.keyboardNavigation
        readonly property bool _pressed: chip._live
            && ((chipArea.pressed && chipArea.containsMouse)
                || chip._spaceHeld)
        // F5: one Tab stop per Flow group (first live chip, or
        // the chip holding focus so Tab leaves the group).
        // Siblings may still be under construction while the Flow changes.
        // Recompute once after their visibility and parentage settle.
        property bool _tabStop: false
        function _updateTabStops() {
            const group = chip._siblings()
            let first = true
            for (const sibling of group) {
                sibling._tabStop = first && sibling._liveNow()
                if (sibling._tabStop) first = false
            }
        }
        width: chip._hasLabel
            ? Math.min(chipText.implicitWidth + 22, chip.maxWidth) : 0
        height: 30; radius: 15
        opacity: chip._hasLabel ? 1 : 0
        objectName: "localFocus"
        LayoutMirroring.enabled: chip._rtl
        LayoutMirroring.childrenInherit: true
        activeFocusOnTab: chip._live && (chip._tabStop || chip.activeFocus)
        function _liveNow() {
            if (!chip.enabled || !chip.visible || !chip._hasLabel)
                return false
            var p = chip.parent
            while (p) {
                if (p.visible === false || p.enabled === false
                        || (p.opacity !== undefined && p.opacity < 0.01))
                    return false
                p = p.parent
            }
            return true
        }
        function _refreshLive() {
            var ok = true; var p = chip.parent
            while (p) {
                if (p.visible === false || p.enabled === false
                        || (p.opacity !== undefined && p.opacity < 0.01))
                    { ok = false; break }
                p = p.parent
            }
            chip._ancestorLive = ok
            Qt.callLater(chip._updateTabStops)
            chip._releaseIfDead()
        }
        function _releaseIfDead() {
            if (chip._liveNow()) return
            chip._spaceHeld = false
            if (chip.activeFocus) chip.focus = false
        }
        function _wireAncestors() {
            for (var i = 0; i < chip._connected.length; ++i) {
                try { chip._connected[i].visibleChanged.disconnect(chip._refreshLive) } catch (e) {}
                try { chip._connected[i].enabledChanged.disconnect(chip._refreshLive) } catch (e) {}
                try { chip._connected[i].opacityChanged.disconnect(chip._refreshLive) } catch (e) {}
                try { chip._connected[i].childrenChanged.disconnect(chip._refreshLive) } catch (e) {}
            }
            chip._connected = []
            var p = chip.parent
            while (p) {
                if (p.visibleChanged) p.visibleChanged.connect(chip._refreshLive)
                if (p.enabledChanged) p.enabledChanged.connect(chip._refreshLive)
                if (p.opacityChanged) p.opacityChanged.connect(chip._refreshLive)
                chip._connected.push(p)
                p = p.parent
            }
            if (chip.parent && chip.parent.childrenChanged)
                chip.parent.childrenChanged.connect(chip._refreshLive)
            chip._refreshLive()
        }
        function _siblings() {
            var out = []
            if (!chip.parent) return out
            var kids = chip.parent.children
            for (var i = 0; i < kids.length; ++i)
                if (kids[i]._isChip === true) out.push(kids[i])
            return out
        }
        function _focusSibling(step) {
            var sibs = chip._siblings()
            var idx = sibs.indexOf(chip)
            for (var n = 1; n <= sibs.length; ++n) {
                var c = sibs[(idx + step * n + sibs.length * n) % sibs.length]
                if (c !== chip && c._liveNow()) { c.forceActiveFocus(); return }
            }
        }
        function _focusEdge(last) {
            var sibs = chip._siblings()
            for (var i = 0; i < sibs.length; ++i) {
                var c = sibs[last ? sibs.length - 1 - i : i]
                if (c._liveNow()) { c.forceActiveFocus(); return }
            }
        }
        function _focusRow(dir) {
            // Up/Down: nearest live chip in the row above/below.
            var sibs = chip._siblings(); var best = null; var bestScore = 1e18
            for (var i = 0; i < sibs.length; ++i) {
                var c = sibs[i]
                if (c === chip || !c._liveNow()) continue
                var dy = c.y - chip.y
                if ((dir < 0 && dy > -4) || (dir > 0 && dy < 4)) continue
                var score = Math.abs(dy) * 1000 + Math.abs(c.x - chip.x)
                if (score < bestScore) { bestScore = score; best = c }
            }
            if (best) best.forceActiveFocus()
            else chip._focusSibling(dir)
        }
        function _typeAhead(text) {
            chip._typeBuffer += text.toLowerCase()
            typeTimer.restart()
            var sibs = chip._siblings()
            var idx = sibs.indexOf(chip)
            for (var n = 1; n <= sibs.length; ++n) {
                var c = sibs[(idx + n) % sibs.length]
                var name = c.label.replace(/^[≠≈\s]+/, "").toLowerCase()
                if (c._liveNow() && name.indexOf(chip._typeBuffer) === 0) {
                    c.forceActiveFocus(); return
                }
            }
            // No match for the whole buffer: retry with last letter.
            chip._typeBuffer = text.toLowerCase()
            for (var m = 1; m <= sibs.length; ++m) {
                var d = sibs[(idx + m) % sibs.length]
                var nm = d.label.replace(/^[≠≈\s]+/, "").toLowerCase()
                if (d._liveNow() && nm.indexOf(chip._typeBuffer) === 0) {
                    d.forceActiveFocus(); return
                }
            }
        }
        function activate(fromMouse) {
            if (!chip._liveNow()) { chip._releaseIfDead(); return }
            var now = Date.now()
            // F6: a double-click is one tap (suggestion chips
            // re-deal their model on the first tap).
            if (fromMouse && now - chip._lastTapMs < 400) return
            chip._lastTapMs = now
            if (chip.copyChip) { chip._copied = true; copiedChipTimer.restart() }
            chip.tapped()
        }
        function _reveal() {
            // Chips live far down the scrolling main column;
            // keyboard focus below the fold must scroll into view.
            var p = chip.parent
            while (p && p.contentY === undefined) p = p.parent
            if (p && chip.activeFocus && chip._liveNow()) {
                var y = chip.mapToItem(p.contentItem, 0, 0).y
                if (y < p.contentY) p.contentY = Math.max(0, y - 8)
                else if (y + chip.height > p.contentY + p.height)
                    p.contentY = y + chip.height - p.height + 8
            }
        }
        onParentChanged: chip._wireAncestors()
        Component.onCompleted: chip._wireAncestors()
        Component.onDestruction: {
            // F5: focused delegate destroyed by a model change
            // hands focus to a live neighbour, never to nowhere.
            if (chip.activeFocus) {
                var sibs = chip._siblings()
                var idx = sibs.indexOf(chip)
                var target = null
                for (var n = 1; n < sibs.length && !target; ++n) {
                    var c = sibs[(idx + n) % sibs.length]
                    if (c !== chip && c._liveNow()) target = c
                }
                if (target) Qt.callLater(function() {
                    if (target && target._liveNow()) target.forceActiveFocus()
                })
            }
            for (var i = 0; i < chip._connected.length; ++i) {
                try { chip._connected[i].visibleChanged.disconnect(chip._refreshLive) } catch (e) {}
                try { chip._connected[i].enabledChanged.disconnect(chip._refreshLive) } catch (e) {}
                try { chip._connected[i].opacityChanged.disconnect(chip._refreshLive) } catch (e) {}
            }
        }
        onVisibleChanged: chip._refreshLive()
        onEnabledChanged: chip._refreshLive()
        onLabelChanged: chip._refreshLive()
        // F3: reveal on keyboard arrival only; a mouse click
        // must not yank the column under the pointer.
        onActiveFocusChanged: {
            if (chip.activeFocus) {
                Theme.noteFocusArrival()
                if (Theme.keyboardNavigation)
                    Qt.callLater(chip._reveal)
            } else chip._spaceHeld = false
        }
        // F2: Space arms on key-down, fires on release, Esc or
        // focus loss cancels; Return/Enter fire once per press.
        Keys.onPressed: function(event) {
            Theme.noteKeyboard()
            if (!chip._liveNow()) { chip._releaseIfDead(); return }
            if (event.key === Qt.Key_Escape && chip._spaceHeld) {
                chip._spaceHeld = false; event.accepted = true; return
            }
            if (event.isAutoRepeat) { event.accepted = true; return }
            if (event.key === Qt.Key_Space) {
                chip._spaceHeld = true; event.accepted = true
            } else if (event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter) {
                chip.activate(false); event.accepted = true
            } else if (event.key === Qt.Key_Left) {
                chip._focusSibling(chip._rtl ? 1 : -1); event.accepted = true
            } else if (event.key === Qt.Key_Right) {
                chip._focusSibling(chip._rtl ? -1 : 1); event.accepted = true
            } else if (event.key === Qt.Key_Up) {
                chip._focusRow(-1); event.accepted = true
            } else if (event.key === Qt.Key_Down) {
                chip._focusRow(1); event.accepted = true
            } else if (event.key === Qt.Key_Home) {
                chip._focusEdge(false); event.accepted = true
            } else if (event.key === Qt.Key_End) {
                chip._focusEdge(true); event.accepted = true
            } else if (event.text.length === 1
                    && event.text.trim().length === 1
                    && !(event.modifiers & (Qt.ControlModifier
                        | Qt.AltModifier | Qt.MetaModifier))) {
                chip._typeAhead(event.text); event.accepted = true
            }
        }
        Keys.onReleased: function(event) {
            if (event.key !== Qt.Key_Space || event.isAutoRepeat) return
            if (chip._spaceHeld) chip.activate(false)
            chip._spaceHeld = false; event.accepted = true
        }
        // F4: disabled info chip (unknown word) is static text
        // AT can read; empty label is inert (see _live/width).
        Accessible.role: chip.enabled ? Accessible.Button
                                      : Accessible.StaticText
        Accessible.name: chip._copied ? qsTr("Copied")
            : chip.enabled ? chip.label
            : chip.sub.length ? chip.label + "  ·  " + chip.sub
                              : chip.label
        Accessible.description: chip.sub
        Accessible.focusable: chip._live
        Accessible.onPressAction: chip.activate(false)
        // F6: hover is the capsuleHover step (selection read as
        // current), pressed steps deeper; drag-off un-presses.
        color: !chip.enabled ? Theme.disabledCapsule
               : chip._pressed ? Theme.sidebarSelectionHover
               : chipArea.containsMouse && chip._live
                 ? Theme.capsuleHover : Theme.grouped
        border.width: chip._focused ? Theme.focusRingWidth + 1 : 1
        border.color: chip._focused ? Theme.focusRing : Theme.separator
        scale: chip._pressed && !Theme.reduceMotion ? Theme.pressScale : 1
        Behavior on color { ColorAnimation { duration: Theme.reduceMotion ? 0 : Theme.hoverMs } }
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        Text { id: chipText; anchors.centerIn: parent
               width: parent.width - 22
               elide: chip._rtl ? Text.ElideLeft : Text.ElideRight
               horizontalAlignment: Text.AlignHCenter
               Accessible.ignored: true
               text: chip._copied ? qsTr("Copied")
                     : chip.sub.length ? chip.label + "  ·  " + chip.sub
                                       : chip.label
               color: chip.enabled ? Theme.text : Theme.disabledText
               font.family: Theme.font
               font.pixelSize: Theme.callout }
        // F7: full label+sub on hover only when elided.
        GlassTooltip {
            text: chip.sub.length ? chip.label + "  ·  " + chip.sub
                                  : chip.label
            shown: chipArea.containsMouse && chipText.truncated
                   && chip._hasLabel }
        Timer { id: copiedChipTimer; interval: 1600
                onTriggered: chip._copied = false }
        Timer { id: typeTimer; interval: 800
                onTriggered: chip._typeBuffer = "" }
        MouseArea { id: chipArea; anchors.fill: parent
                    // Right-click opens the chip's context menu
                    // where one is wired (glossary entries);
                    // middle swallowed; wheel untouched so the
                    // column still scrolls over a chip.
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                     | Qt.MiddleButton
                    hoverEnabled: chip._live
                    enabled: chip._hasLabel && chip._ancestorLive
                    cursorShape: chip._live ? Qt.PointingHandCursor
                                            : Qt.ArrowCursor
                    onClicked: function(mouse) {
                        if (!chip._liveNow()) return
                        Theme.noteMouseFocus()
                        chip.forceActiveFocus()
                        if (mouse.button === Qt.RightButton) {
                            var pt = chip.mapToItem(win.contentItem,
                                                    mouse.x, mouse.y)
                            chip.contextRequested(pt.x, pt.y)
                        } else if (mouse.button === Qt.LeftButton)
                            chip.activate(true)
                    }
                    onDoubleClicked: function(mouse) { mouse.accepted = true } }
    }
    component SectionLabel: GlassSectionLabel { }
    // Language dropdown button (mac Translate grammar): pill with
    // the language name and a chevron; opens the searchable
    // picker popover. Keyboard + Accessible press included.
    component LangButton: Rectangle {
        id: langBtn
        property string code: "en"
        property string sideLabel: ""
        property bool open: false
        property var prevFocus: null
        property var nextFocus: null
        signal tapped(string initialQuery)
        readonly property bool offline:
            Translator.isOfflineLang(langBtn.code)
        height: 36; radius: 18
        LayoutMirroring.enabled:
            Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        color: !langBtn.enabled ? Theme.disabledCapsule
               : langBtn.open ? Theme.selection
               : langBtnArea.containsMouse ? Theme.capsuleHover
                                           : Theme.capsule
        border.width: 1
        border.color: langBtn.activeFocus && langBtn.enabled
                      ? Theme.focusRing : Theme.hairline
        Behavior on color { ColorAnimation { duration: Theme.reduceMotion ? 0 : Theme.hoverMs } }
        scale: langBtnArea.pressed && langBtn.enabled
               && !Theme.reduceMotion ? Theme.pressScale : 1
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        activeFocusOnTab: langBtn.enabled
        function activate(query) {
            if (langBtn.enabled) langBtn.tapped(query || "") }
        Keys.onPressed: function(event) {
            if (!langBtn.enabled || event.isAutoRepeat) return
            if (event.key === Qt.Key_Space
                    || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter
                    || event.key === Qt.Key_Down
                    || event.key === Qt.Key_Up) {
                langBtn.activate(""); event.accepted = true
            } else if (event.key === Qt.Key_Left && langBtn.prevFocus) {
                langBtn.prevFocus.forceActiveFocus()
                event.accepted = true
            } else if (event.key === Qt.Key_Right && langBtn.nextFocus) {
                langBtn.nextFocus.forceActiveFocus()
                event.accepted = true
            } else if (event.text.length === 1
                    && event.text.trim().length === 1
                    && !(event.modifiers
                         & (Qt.ControlModifier | Qt.AltModifier
                            | Qt.MetaModifier))) {
                // Type-ahead: open the picker already searching.
                langBtn.activate(event.text); event.accepted = true
            }
        }
        Accessible.role: Accessible.Button
        Accessible.focusable: langBtn.enabled
        Accessible.checked: langBtn.open
        Accessible.name: (langBtn.sideLabel.length > 0
                ? qsTr("%1 language: %2").arg(langBtn.sideLabel)
                : qsTr("Language: %2"))
            .arg(win.langButtonLabel(langBtn.code))
            + (langBtn.offline ? qsTr(", works offline")
               : langBtn.code !== "auto" ? qsTr(", online") : "")
        Accessible.description:
            qsTr("Press to choose from all languages.")
        Accessible.onPressAction: langBtn.activate("")
        Rectangle { anchors.fill: parent
                    anchors.margins: -Theme.focusRingOffset
                    radius: parent.radius + Theme.focusRingOffset
                    color: "transparent"
                    visible: langBtn.activeFocus && langBtn.enabled
                    border.width: Theme.focusRingWidth
                    border.color: Theme.focusRing }
        Text { anchors.left: parent.left; anchors.leftMargin: 16
               anchors.right: offlinePillTag.visible
                              ? offlinePillTag.left : langChevron.left
               anchors.rightMargin: 6
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight
               Accessible.ignored: true
               text: win.langButtonLabel(langBtn.code)
               color: langBtn.enabled ? Theme.text
                                      : Theme.disabledText
               font.family: Theme.font
               font.pixelSize: Theme.callout
               font.weight: Font.DemiBold }
        Text { id: offlinePillTag
               visible: langBtn.offline
               anchors.right: langChevron.left
               anchors.rightMargin: 6
               anchors.verticalCenter: parent.verticalCenter
               Accessible.ignored: true
               text: qsTr("Offline")
               color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.subhead }
        GlassIcon { id: langChevron; name: "chevron-down"
                    width: 14; height: 14; color: Theme.muted
                    Accessible.ignored: true
                    rotation: langBtn.open ? 180 : 0
                    Behavior on rotation { NumberAnimation {
                        duration: Theme.reduceMotion ? 0
                                  : Theme.pressMs
                        easing.type: Easing.OutCubic } }
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter }
        MouseArea { id: langBtnArea; anchors.fill: parent
                    hoverEnabled: langBtn.enabled
                    enabled: langBtn.enabled
                    onClicked: { langBtn.forceActiveFocus()
                                 langBtn.activate("") } }
    }
    // Searchable language picker: search field + scrollable list
    // of every language (native name, Offline tag for the bundled
    // dictionary trio, checkmark on the current one). The source
    // picker also offers Detect language. Enter picks the first
    // match; Esc / click-away closes (GlassPopover).
    component LangPicker: GlassPopover {
        id: picker
        property string side: "from"
        property string current: "en"
        property string query: ""
        signal picked(string code)
        panelWidth: 348; panelHeight: 470
        function openPicker(anchor, code, initialQuery) {
            // Already open: never silently reset query/current
            // (batch779 F1); one picker at a time.
            if (picker.shown) return
            win.closeOtherPicker(picker.side)
            picker.current = code
            picker.query = initialQuery || ""
            pickerSearch.text = picker.query
            picker.openAt(anchor)
            pickerSearch.forceActiveFocus()
        }
        function focusRow(i) {
            var it = pickerList.itemAtIndex(i)
            if (it) it.forceActiveFocus()
            else pickerSearch.forceActiveFocus()
        }
        function rows() {
            var out = []
            var q = picker.query.trim().toLowerCase()
            if (picker.side === "from"
                    && (q.length === 0
                        || "detect language".indexOf(q) >= 0
                        || "auto".indexOf(q) >= 0))
                out.push({ code: "auto", name: qsTr("Detect language"),
                           native: "", offline: false })
            var hits = Translator.searchLanguages(picker.query)
            for (var i = 0; i < hits.length; ++i) out.push(hits[i])
            return out
        }
        Column { anchors.fill: parent; spacing: 8
            GlassTextField { id: pickerSearch; width: parent.width
                search: true; clearButton: true
                placeholder: qsTr("Search languages…")
                Accessible.name: qsTr("Search languages")
                onTextChanged: picker.query = text
                onAccepted: {
                    var r = picker.rows()
                    if (r.length > 0) {
                        picker.suppressFocusReturn = true
                        picker.picked(r[0].code); picker.close() } }
                Keys.onEscapePressed: picker.close()
                Keys.onTabPressed: function(event) {
                    event.accepted = true
                    if (pickerList.count > 0) picker.focusRow(0) }
                Keys.onBacktabPressed: function(event) {
                    event.accepted = true
                    if (pickerList.count > 0)
                        picker.focusRow(pickerList.count - 1) } }
            Text { width: parent.width; wrapMode: Text.Wrap
                   visible: picker.rows().length === 0
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   text: qsTr("No language matches “%1”.").arg(picker.query) }
            ListView { id: pickerList; width: parent.width
                height: parent.height - pickerSearch.height - 8
                clip: true; spacing: 2
                model: picker.rows()
                delegate: Rectangle { id: langRow
                    required property var modelData
                    required property int index
                    width: pickerList.width; height: 38
                    radius: Theme.radiusRow
                    readonly property bool isCurrent:
                        langRow.modelData.code === picker.current
                    color: langRowArea.containsMouse ? Theme.hover
                           : langRow.isCurrent ? Theme.selection
                                               : "transparent"
                    border.width: langRow.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    activeFocusOnTab: true
                    function activate() {
                        picker.suppressFocusReturn = true
                        picker.picked(langRow.modelData.code)
                        picker.close() }
                    Keys.onPressed: function(event) {
                        if (event.isAutoRepeat) return
                        if (event.key === Qt.Key_Space
                                || event.key === Qt.Key_Return
                                || event.key === Qt.Key_Enter) {
                            langRow.activate(); event.accepted = true
                        } else if (event.key === Qt.Key_Escape) {
                            picker.close(); event.accepted = true
                        } else if (event.key === Qt.Key_Down
                                && langRow.index + 1 < pickerList.count) {
                            picker.focusRow(langRow.index + 1)
                            event.accepted = true
                        } else if (event.key === Qt.Key_Up) {
                            if (langRow.index > 0)
                                picker.focusRow(langRow.index - 1)
                            else pickerSearch.forceActiveFocus()
                            event.accepted = true
                        }
                    }
                    Keys.onTabPressed: function(event) {
                        if (langRow.index + 1 >= pickerList.count) {
                            event.accepted = true
                            pickerSearch.forceActiveFocus() } }
                    Keys.onBacktabPressed: function(event) {
                        if (langRow.index === 0) {
                            event.accepted = true
                            pickerSearch.forceActiveFocus() } }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: langRow.modelData.name
                        + (langRow.modelData.offline
                           ? qsTr(", works offline") : "")
                    Accessible.checked: langRow.isCurrent
                    Accessible.onPressAction: langRow.activate()
                    GlassIcon { visible: langRow.isCurrent
                        name: "check"; width: 13; height: 13
                        color: Theme.accentText
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter }
                    Text { anchors.left: parent.left
                           anchors.leftMargin: 30
                           anchors.right: offlineTag.left
                           anchors.rightMargin: 8
                           anchors.verticalCenter: parent.verticalCenter
                           elide: Text.ElideRight
                           text: langRow.modelData.native.length > 0
                                 && langRow.modelData.native
                                    !== langRow.modelData.name
                               ? langRow.modelData.name + "  ·  "
                                 + langRow.modelData.native
                               : langRow.modelData.name
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.callout }
                    Text { id: offlineTag
                           visible: langRow.modelData.offline === true
                           anchors.right: parent.right
                           anchors.rightMargin: 12
                           anchors.verticalCenter: parent.verticalCenter
                           text: qsTr("Offline")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead }
                    MouseArea { id: langRowArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: langRow.activate() } } } }
    }

    // Pure content ground (white light / near-black dark); glass is
    // chrome only — floating sidebar + toolbar capsules float over it.
    Rectangle { anchors.fill: parent; z: -2
                radius: win.chromeActive ? Theme.windowRadius : 0
                color: Theme.contentGlass }
    Text { id: liveRegion; visible: false; text: win.liveMessage; font.family: Theme.font
           Accessible.role: Accessible.StaticText
           Accessible.name: win.liveMessage }

    // ================= unified toolbar =================
    GlassToolbar {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 2
        TrafficLights {
                        anchors.left: parent.left; anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Column { anchors.left: parent.left; anchors.leftMargin: 72
                 anchors.verticalCenter: parent.verticalCenter; spacing: 0
            Text { text: qsTr("Translate"); color: Theme.text
                   width: 180; elide: Text.ElideRight
                   font.family: Theme.font; font.pixelSize: Theme.title3
                   font.weight: Font.DemiBold }
            }
        GlassGroup { anchors.right: parent.right; anchors.rightMargin: 54
                     anchors.verticalCenter: parent.verticalCenter
            GlassIconButton { icon: "recents"; label: qsTr("History")
                selected: win.sideOpen && win.sideTab === "history"
                onClicked: { if (win.sideOpen && win.sideTab === "history") win.closeSidebar()
                             else { win.sideTab = "history"; win.sideOpen = true } } }
            GlassIconButton { icon: "star"; label: qsTr("Favourites")
                selected: win.sideOpen && win.sideTab === "favourites"
                onClicked: { if (win.sideOpen && win.sideTab === "favourites") win.closeSidebar()
                             else { win.sideTab = "favourites"; win.sideOpen = true } } } }
    }

    Item {
        anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        // ================= main =================
        Item {
            anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
            width: parent.width - (win.sideOpen && !win.sideOverlay ? 296 : 0)
            Behavior on width { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.springMs; easing.type: Easing.OutCubic } }
            Flickable { id: mainFlick; anchors.fill: parent; clip: true
                        // Each tab is its own screen: a scroll
                        // offset earned in Practice (long
                        // phrasebook) must not leave Dictionary
                        // showing blank space below its content.
                        Connections { target: win
                            function onSectionChanged() {
                                mainFlick.contentY = 0 } }
                        boundsBehavior: Flickable.StopAtBounds
                        activeFocusOnTab: true
                        // No Keys.onHome/End/PageUp/PageDownPressed in
                        // QtQuick: any one fails the whole component
                        // load. Generic dispatch (shell-degraded fix).
                        Keys.onPressed: event => {
                            if (event.key === Qt.Key_PageDown) { contentY = Math.min(Math.max(0, contentHeight - height), contentY + height * 0.9); event.accepted = true }
                            else if (event.key === Qt.Key_PageUp) { contentY = Math.max(0, contentY - height * 0.9); event.accepted = true }
                        }
                        contentHeight: mainCol.implicitHeight + 34
                Column { id: mainCol
                         x: Theme.pageMargin; y: 16
                         width: parent.width - Theme.pageMargin * 2
                         spacing: 16
                    // Section tabs: ALWAYS visible at the top
                    // (they used to sit below the panes, under
                    // the fold, so only Translate ever showed).
                    Item { width: parent.width; height: Theme.segmentedH
                        GlassSegmented {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.verticalCenter: parent.verticalCenter
                            label: qsTr("Section")
                            options: [
                                { label: qsTr("Translate"), value: "translate" },
                                { label: qsTr("Tools"), value: "tools" },
                                { label: qsTr("Practice"), value: "practice" },
                                { label: qsTr("Dictionary"), value: "dictionary" } ]
                            value: win.section
                            onChanged: function(v) { win.section = v; win.focusSection() } } }
                    // language bar: dropdown pickers + swap disc
                    Item { width: parent.width; height: 40
                           visible: win.section === "translate"
                        // Segmented minimum (284) x2 + swap would
                        // overlap at the 820 minimum window; cap
                        // each picker to half the bar (labels elide
                        // inside their cells instead of colliding).
                        LangButton { id: fromLangBtn; objectName: "fromLangBtn"
                                         anchors.left: parent.left
                                         anchors.verticalCenter: parent.verticalCenter
                                         width: (parent.width - 56) / 2
                            code: win.fromLang
                            sideLabel: qsTr("Source")
                            open: fromPicker.shown
                            prevFocus: toLangBtn; nextFocus: swapDisc
                            onTapped: function(q) {
                                fromPicker.openPicker(
                                    fromLangBtn, win.fromLang, q) } }
                        // Soft shadow (glass-ui pattern: offset
                        // shadowSoft rect), accent focus ring
                        // outside the disc, hover wash. Glyph is
                        // shuffle (crossing arrows = swap), not the
                        // translate globe.
                        Rectangle { anchors.centerIn: parent
                                    anchors.verticalCenterOffset: 3
                                    width: 42; height: 42; radius: 21
                                    color: Theme.shadowSoft
                                    opacity: Theme.reduceTransparency
                                             ? 0 : 0.55 }
                        Rectangle { id: swapDisc; anchors.centerIn: parent
                                    width: 40; height: 40; radius: 20
                                    color: !win.canSwap ? Theme.disabledCapsule : swapArea.containsMouse
                                           ? Theme.capsuleHover
                                           : Theme.capsule
                                    border.width: 1
                                    border.color: Theme.hairline
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.reduceMotion ? 0 : Theme.hoverMs } }
                                    activeFocusOnTab: win.canSwap
                                    enabled: win.canSwap
                                    Keys.onSpacePressed: if (win.canSwap) win.swap()
                                    Keys.onReturnPressed: if (win.canSwap) win.swap()
                                    Keys.onEnterPressed: if (win.canSwap) win.swap()
                                    scale: swapArea.pressed && !Theme.reduceMotion ? Theme.pressScale : 1
                                    Behavior on scale { NumberAnimation {
                                        duration: Theme.reduceMotion ? 0
                                                  : Theme.pressMs
                                        easing.type: Easing.OutCubic } }
                            Rectangle { anchors.fill: parent; radius: 20
                                        color: Theme.hover
                                        opacity: swapArea.containsMouse && win.canSwap ? 1 : 0
                                        Behavior on opacity { NumberAnimation {
                                            duration: Theme.reduceMotion ? 0 : Theme.fadeMs } } }
                            Rectangle { anchors.centerIn: parent
                                        width: 46; height: 46; radius: 23
                                        color: "transparent"
                                        visible: swapDisc.activeFocus
                                        border.width: 1
                                        border.color: Theme.focusRing }
                            GlassIcon { anchors.centerIn: parent
                                        name: "shuffle"
                                        rotation: win.swapRot
                                        Behavior on rotation { NumberAnimation {
                                            duration: Theme.reduceMotion ? 0 : Theme.springMs
                                            easing.type: Easing.OutCubic } }
                                        width: 19; height: 19; color: Theme.text }
                            MouseArea { id: swapArea; anchors.fill: parent
                                        hoverEnabled: win.canSwap; enabled: win.canSwap
                                        onClicked: win.swap() }
                            Accessible.role: Accessible.Button
                            Accessible.focusable: win.canSwap
                            Accessible.name: qsTr("Swap languages")
                            Accessible.description: !win.canSwap ? qsTr("Detect a language first") : qsTr("%1 to %2")
                                .arg(win.langLabel(win.fromLang))
                                .arg(win.langLabel(win.toLang))
                            Accessible.onPressAction: win.swap() }
                        LangButton { id: toLangBtn; objectName: "toLangBtn"
                                         anchors.right: parent.right
                                         anchors.verticalCenter: parent.verticalCenter
                                         width: (parent.width - 56) / 2
                            code: win.toLang
                            sideLabel: qsTr("Target")
                            open: toPicker.shown
                            prevFocus: swapDisc; nextFocus: fromLangBtn
                            onTapped: function(q) {
                                toPicker.openPicker(
                                    toLangBtn, win.toLang, q) } } }
                    // Recent language pairs (persisted), one tap
                    // back; the current pair is not repeated.
                    Flow { width: parent.width; spacing: 8
                           layoutDirection: Qt.application.layoutDirection
                           visible: win.section === "translate"
                                    && Translator.recentPairs.length > 1
                        Text { text: qsTr("Recent"); color: Theme.muted
                               font.family: Theme.font; font.pixelSize: Theme.callout
                               height: 30
                               verticalAlignment: Text.AlignVCenter }
                        Repeater { model: Translator.recentPairs
                            Chip { required property var modelData
                                   visible: !(modelData.from === win.fromLang
                                              && modelData.to === win.toLang)
                                   label: win.langName(modelData.from) + win.chipArrow()
                                          + win.langName(modelData.to)
                                   onTapped: {
                                       win.fromLang = modelData.from
                                       win.toLang = modelData.to
                                       win.persistPair(); win.run()
                                       win.fadeResult()
                                       input.forceActiveFocus() } } } }
                    // panes as grouped inset cards
                    Row { id: paneRow; width: parent.width; spacing: 12
                          visible: win.section === "translate"
                          // Fill the window: fixed 258 left the
                          // bottom half dead at default height.
                          readonly property real fillH:
                              Math.max(258, mainFlick.height - 196)
                          height: Math.max(fillH,
                                           sourceCol.implicitHeight + 32,
                                           targetCol.implicitHeight + 32)
                        GlassPanel { width: (parent.width - 12) / 2; height: paneRow.height
                                     radius: Theme.radiusCard
                                     color: Theme.glass
                                     border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
                            Column { id: sourceCol; anchors.fill: parent
                                     anchors.margins: 16; spacing: 8
                                Row { width: parent.width; spacing: 8
                                    Text { id: fromTitle
                                           // Bound by the action capsule:
                                           // title+actions overflowed
                                           // the pane at minimum width.
                                           width: Math.min(implicitWidth,
                                               Math.max(36, parent.width
                                                   - fromActions.width - 8))
                                           elide: Text.ElideRight
                                           text: win.fromLang === "auto"
                                               && win.onlineDetected.length > 0
                                               ? qsTr("Detected: %1").arg(
                                                     win.langName(win.onlineDetected))
                                               : win.langLabel(win.fromLang)
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.title3
                                           font.weight: Font.DemiBold
                                           anchors.verticalCenter: parent.verticalCenter }
                                    Item { width: Math.max(0, parent.width
                                                  - fromTitle.width
                                                  - fromActions.width - 16)
                                           height: 1 }
                                    GlassGroup { id: fromActions
                                        GlassIconButton {
                                            visible: Translator.speechAvailable
                                                     && Translator.isOfflineLang(win.fromLang)
                                            icon: Translator.speaking
                                                  && Translator.speakingSide === "source"
                                                  ? "stop" : "sound"
                                            label: Translator.speaking
                                                   && Translator.speakingSide === "source"
                                                   ? qsTr("Stop speaking")
                                                   : qsTr("Listen")
                                            selected: Translator.speaking
                                                      && Translator.speakingSide === "source"
                                            enabled: Translator.speechAvailable
                                                     && (input.text.trim().length > 0
                                                     || (Translator.speaking
                                                         && Translator.speakingSide === "source"))
                                            onClicked: win.listenSource() }
                                        GlassIconButton { icon: "paste"
                                            label: qsTr("Paste")
                                            onClicked: { input.text = Translator.clipboardText(); win.run() } }
                                        GlassIconButton { icon: "copy"
                                            label: qsTr("Copy source")
                                            enabled: input.text.trim().length > 0
                                            onClicked: Translator.copyText(input.text) }
                                        GlassIconButton { icon: "x"
                                            label: qsTr("Clear")
                                            enabled: input.text.length > 0
                                            onClicked: win.clearInput() } } }
                                // Same height as the result pane so
                                // the two cards' text baselines align.
                                Item { width: parent.width
                                           height: Math.max(124, paneRow.fillH - 112)
                                    Flickable { id: inputFlick
                                        anchors.fill: parent; clip: true
                                        boundsBehavior: Flickable.StopAtBounds
                                        contentHeight: Math.max(height,
                                            input.implicitHeight)
                                        WheelHandler { onWheel: event => {
                                            var maxY = Math.max(0, parent.contentHeight - parent.height)
                                            if ((parent.contentY <= 0 && event.angleDelta.y > 0) || (parent.contentY >= maxY && event.angleDelta.y < 0)) {
                                                mainFlick.contentY = Math.max(0, Math.min(Math.max(0, mainFlick.contentHeight - mainFlick.height), mainFlick.contentY - event.angleDelta.y))
                                                event.accepted = true
                                            } else event.accepted = false } }
                                    TextEdit { id: input; objectName: "sourceInput"; width: inputFlick.width
                                               height: Math.max(inputFlick.height,
                                                   implicitHeight)
                                               color: Theme.text; font.family: Theme.font
                                               font.pixelSize: Translator.paneFontSize; wrapMode: TextEdit.Wrap
                                               // No TextEdit.lineHeight in
                                               // Qt Quick (fatal); document
                                               // leading, matching the 1.3
                                               // placeholder Text below.
                                               Component.onCompleted:
                                                   Leading.apply(
                                                       input.textDocument, 1.3)
                                               selectByMouse: true
                                               horizontalAlignment: win.isRtlLang(win.fromLang === "auto" ? win.onlineDetected : win.fromLang) ? TextEdit.AlignRight : TextEdit.AlignLeft
                                               selectionColor: Theme.selection
                                               selectedTextColor: Theme.text
                                               Accessible.role: Accessible.EditableText
                                               Accessible.name: qsTr("Text to translate from %1")
                                                   .arg(win.langLabel(win.fromLang))
                                               cursorDelegate: Rectangle {
                                                   width: 2; color: Theme.accentText
                                                   visible: input.activeFocus }
                                               onTextChanged: win.run()
                                               onCursorPositionChanged: {
                                                   var r = positionToRectangle(cursorPosition)
                                                   if (r.y < inputFlick.contentY)
                                                       inputFlick.contentY = Math.max(0, r.y - 8)
                                                   else if (r.y + r.height > inputFlick.contentY + inputFlick.height)
                                                       inputFlick.contentY = r.y + r.height - inputFlick.height + 8
                                               }
                                               Keys.onEscapePressed: input.focus = false } } // F4 Esc resigns, never destroys text
                                    GlassScrollBar { target: inputFlick; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom }
                                    Text { visible: input.text.length === 0
                                           width: parent.width
                                           wrapMode: Text.Wrap
                                           text: win.fromLang === "en" ? qsTr("Type English words or a phrase…")
                                               : win.fromLang === "hi" ? qsTr("हिंदी शब्द लिखें… (romanised works too)")
                                               : win.fromLang === "mr" ? qsTr("मराठी शब्द लिहा… (romanised works too)")
                                               : win.fromLang === "auto" ? qsTr("Type or paste text — its language is detected online…")
                                               : qsTr("Type %1 text…").arg(win.langName(win.fromLang))
                                           color: Theme.muted; font.family: Theme.font; font.pixelSize: Translator.paneFontSize
                                           lineHeight: 1.3 } }
                                // Romanisation of the source itself
                                // (stored forms only), when the
                                // source is Hindi/Marathi.
                                Text { width: parent.width; elide: Text.ElideRight
                                       height: 18
                                       opacity: win.sourceRoman.length > 0
                                                && win.fromLang !== "en" ? 1 : 0
                                       Accessible.role: Accessible.StaticText
                                       Accessible.name: text
                                       Accessible.ignored: opacity <= 0
                                       text: win.sourceRoman; color: Theme.accentText
                                       font.family: Theme.font; font.pixelSize: 14
                                       font.italic: true }
                                // Language guess is offered, never
                                // applied on its own.
                                Flow { width: parent.width; spacing: 8
                                       layoutDirection: Qt.application.layoutDirection
                                       visible: win.detectedLang.length > 0
                                                && win.detectedLang !== win.fromLang
                                                && input.text.trim().length > 0
                                    Chip { maxWidth: parent.width
                                           label: qsTr("Looks like %1 (%2%) — use as source")
                                               .arg(win.langName(win.detectedLang))
                                               .arg(win.detectedConfidence)
                                           sub: qsTr("heuristic guess")
                                           Accessible.description: qsTr("The text looks like %1 with %2 percent confidence. This is a dictionary heuristic, not a language model. Press to use it as the source language.")
                                               .arg(win.langName(win.detectedLang))
                                               .arg(win.detectedConfidence)
                                           onTapped: win.setFrom(win.detectedLang) } }
                                // Wraps at narrow widths instead of
                                // squeezing the buttons off the pane.
                                Flow { width: parent.width; spacing: 8
                                       layoutDirection: Qt.application.layoutDirection
                                    Text { id: charCount
                                           Accessible.role: Accessible.StaticText
                                           Accessible.name: text
                                           width: Math.min(implicitWidth,
                                                           parent.width)
                                           elide: Text.ElideRight
                                           text: { var st = Translator.textStats(input.text)
                                                   return qsTr("%1 characters · %2 words · %3 sentence(s)")
                                                       .arg(st.characters).arg(st.words)
                                                       .arg(st.sentences)
                                                       + (st.words >= 30
                                                          ? qsTr(" · ~%1s read").arg(st.readingSeconds)
                                                          : "") }
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: Theme.subhead
                                           height: 30
                                           verticalAlignment: Text.AlignVCenter }
                                    // Dictation: tap to record in the
                                    // source language, tap again to
                                    // stop and transcribe (appended
                                    // to the pane), tap while
                                    // transcribing to cancel. The
                                    // label is the real backend state;
                                    // failures land in the error line
                                    // and never wipe the typed text.
                                    GlassButton { id: dictateButton
                                        visible: Translator.isOfflineLang(win.fromLang)
                                                 && (Translator.dictationAvailable
                                                 || Translator.dictationState !== "idle")
                                        enabled: Translator.dictationAvailable
                                                 || Translator.dictationState !== "idle"
                                        label: Translator.dictationState === "recording"
                                               ? qsTr("Listening… Stop")
                                               : Translator.dictationState === "transcribing"
                                               ? qsTr("Transcribing… Cancel")
                                               : qsTr("Dictate…")
                                        onClicked: win.dictate() }
                                    // Image OCR: picker here, or drop
                                    // an image on the pane. While a
                                    // read runs the button cancels it;
                                    // failures land in the error line
                                    // and never wipe the typed text.
                                    GlassButton { id: imageButton
                                        visible: Translator.isOfflineLang(win.fromLang)
                                                 && (Translator.ocrAvailable
                                                 || Translator.ocrBusy)
                                        enabled: Translator.ocrAvailable
                                                 || Translator.ocrBusy
                                        label: Translator.ocrBusy
                                               ? qsTr("Reading image… Cancel")
                                               : qsTr("From image…")
                                        onClicked: Translator.ocrBusy
                                            ? Translator.cancelOcr()
                                            : imageDialog.open() } } }
                            // Drop an image anywhere on the source
                            // pane to read its text in the source
                            // language; the ring shows the target.
                            DropArea { anchors.fill: parent
                                onDropped: drop => {
                                    if (drop.hasUrls && drop.urls.length > 0) {
                                        Translator.recognizeImage(
                                            String(drop.urls[0]),
                                            win.fromLang)
                                        drop.acceptProposedAction()
                                    } }
                                Rectangle { anchors.fill: parent
                                    radius: Theme.radiusCard; color: "transparent"
                                    visible: parent.containsDrag
                                    border.width: 2
                                    border.color: Theme.accentText } } }
                        GlassPanel { width: (parent.width - 12) / 2
                                     height: paneRow.height
                                     radius: Theme.radiusCard
                                     color: Theme.glass
                                     border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
                            Column { id: targetCol; anchors.fill: parent
                                     anchors.margins: 16; spacing: 8
                                Row { width: parent.width; spacing: 8
                                    Text { id: toTitle
                                           width: Math.min(implicitWidth,
                                               Math.max(36, parent.width
                                                   - toActions.width - 8))
                                           elide: Text.ElideRight
                                           text: win.langLabel(win.toLang)
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.title3
                                           font.weight: Font.DemiBold
                                           anchors.verticalCenter: parent.verticalCenter }
                                    Item { width: Math.max(0, parent.width
                                                  - toTitle.width
                                                  - toActions.width - 16)
                                           height: 1 }
                                    GlassGroup { id: toActions
                                        GlassIconButton {
                                            visible: Translator.speechAvailable
                                                     && Translator.isOfflineLang(win.toLang)
                                            icon: Translator.speaking
                                                  && Translator.speakingSide === "target"
                                                  ? "stop" : "sound"
                                            label: Translator.speaking
                                                   && Translator.speakingSide === "target"
                                                   ? qsTr("Stop speaking")
                                                   : qsTr("Listen")
                                            selected: Translator.speaking
                                                      && Translator.speakingSide === "target"
                                            enabled: Translator.speechAvailable
                                                     && (win.result.length > 0
                                                     || (Translator.speaking
                                                         && Translator.speakingSide === "target"))
                                            onClicked: win.listenTarget() }
                                        GlassIconButton { icon: "star"
                                            label: win.isFav(input.text.trim())
                                                   ? qsTr("Remove favourite")
                                                   : qsTr("Favourite")
                                            selected: win.isFav(input.text.trim())
                                            enabled: input.text.trim().length > 0
                                                 && (win.known > 0 || win.onlineResult)
                                            onClicked: win.toggleFav() }
                                        GlassIconButton {
                                            icon: win.copied ? "check" : "copy"
                                            label: win.copied ? qsTr("Copied") : qsTr("Copy")
                                            enabled: win.result.length > 0
                                            onClicked: win.copyResult() }
                                        // copy-stack, not share/export: the action copies.
                                        GlassIconButton { icon: "copy-stack"
                                            label: qsTr("Copy both")
                                            enabled: win.result.length > 0
                                            onClicked: win.copyBoth() } } }
                                Item { id: resultPane
                                       width: parent.width
                                       height: Math.max(124, paneRow.fillH - 112)
                                    NumberAnimation { id: resultFade
                                        target: resultPane
                                        property: "opacity"; to: 1
                                        duration: Theme.reduceMotion ? 0 : Theme.fadeMs
                                        easing.type: Easing.OutCubic }
                                    Flickable { id: resultFlick; anchors.fill: parent; clip: true
                                        boundsBehavior: Flickable.StopAtBounds
                                        contentHeight: Math.max(height,
                                            resultEdit.implicitHeight)
                                        WheelHandler { onWheel: event => {
                                            var maxY = Math.max(0, parent.contentHeight - parent.height)
                                            if ((parent.contentY <= 0 && event.angleDelta.y > 0) || (parent.contentY >= maxY && event.angleDelta.y < 0)) {
                                                mainFlick.contentY = Math.max(0, Math.min(Math.max(0, mainFlick.contentHeight - mainFlick.height), mainFlick.contentY - event.angleDelta.y))
                                                event.accepted = true
                                            } else event.accepted = false } }
                                    TextEdit { id: resultEdit
                                               width: parent.width
                                               height: Math.max(parent.height,
                                                   implicitHeight)
                                               readOnly: true
                                               cursorVisible: resultEdit.activeFocus
                                               activeFocusOnTab: true
                                               horizontalAlignment: win.isRtlLang(win.toLang) ? TextEdit.AlignRight : TextEdit.AlignLeft
                                               Accessible.description: win.roman
                                               selectByMouse: true; textFormat: TextEdit.RichText
                                               text: win.resultRich
                                               Component.onCompleted:
                                                   Leading.apply(
                                                       resultEdit.textDocument, 1.3)
                                               selectionColor: Theme.selection
                                               selectedTextColor: Theme.text
                                               Accessible.role: Accessible.StaticText
                                               Accessible.name: win.result.length > 0
                                                   ? win.result
                                                   : qsTr("Translation appears here")
                                               color: Theme.text; font.family: Theme.font
                                               font.pixelSize: Translator.paneFontSize; wrapMode: TextEdit.Wrap } }
                                    GlassScrollBar { target: resultFlick; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom }
                                    Text { visible: win.result.length === 0
                                           width: parent.width
                                           wrapMode: Text.Wrap
                                           text: qsTr("Translation appears here")
                                           color: Theme.muted; font.family: Theme.font; font.pixelSize: Translator.paneFontSize
                                           lineHeight: 1.3 } }
                                Text { width: parent.width; elide: Text.ElideRight
                                       height: 18
                                       opacity: win.roman.length > 0
                                                && win.toLang !== "en" ? 1 : 0
                                       Accessible.role: Accessible.StaticText
                                       Accessible.name: text
                                       Accessible.ignored: opacity <= 0
                                       text: win.roman; color: Theme.accentText
                                       font.family: Theme.font; font.pixelSize: 14
                                       font.italic: true }
                                Flow { width: parent.width; spacing: 8
                                       layoutDirection: Qt.application.layoutDirection
                                    Text { width: Math.min(implicitWidth,
                                                           parent.width)
                                           elide: Text.ElideRight
                                           height: 24
                                           verticalAlignment: Text.AlignVCenter
                                           visible: Translator.onlineBusy
                                               || win.onlineResult
                                               || win.onlineError.length > 0
                                               || !win.offlinePair
                                           color: win.onlineError.length > 0
                                               ? Theme.dangerText
                                               : Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead
                                           Accessible.role: Accessible.StaticText
                                           Accessible.name: text
                                           text: Translator.onlineBusy
                                               ? qsTr("Translating online…")
                                               : win.onlineError.length > 0
                                               ? win.onlineError
                                               : win.onlineResult
                                               ? qsTr("Online translation · Google Translate service")
                                               : qsTr("Online translation — text is sent to the Google Translate service") }
                                    GlassButton {
                                        label: qsTr("Full-sentence online translation")
                                        visible: win.offlinePair
                                            && input.text.trim().length > 0
                                            && !win.onlineResult
                                        enabled: !Translator.onlineBusy
                                        onClicked: win.translateOnlineNow() }
                                    Rectangle { width: Math.min(
                                                    covText.implicitWidth + 20,
                                                    parent.width)
                                                height: 24; radius: 12
                                                visible: win.total > 0
                                                         && !win.onlineResult
                                                color: win.known === win.total
                                                       ? Theme.selection
                                                       : Theme.capsule
                                                Behavior on color { ColorAnimation {
                                                    duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
                                                Behavior on width { NumberAnimation {
                                                    duration: Theme.reduceMotion ? 0 : Theme.springMs
                                                    easing.type: Easing.OutCubic } }
                                        Accessible.role: Accessible.StaticText
                                        Accessible.name: covText.text
                                        Text { id: covText; anchors.centerIn: parent
                                               width: parent.width - 20
                                               elide: Text.ElideRight
                                               horizontalAlignment: Text.AlignHCenter
                                               text: (win.known === win.total
                                                   ? qsTr("All %1 known").arg(win.total)
                                                   : qsTr("%1 of %2 known — unknown marked [?word]")
                                                       .arg(win.known).arg(win.total))
                                                   + (win.derived > 0
                                                      ? qsTr(" · %1 via root word").arg(win.derived)
                                                      : "")
                                               color: Theme.text; font.family: Theme.font
                                               font.pixelSize: Theme.subhead } }
                                    Repeater { model: win.numberWords
                                        Chip { required property var modelData
                                               copyChip: true
                                               maxWidth: parent.width
                                               label: String(modelData.value)
                                               sub: modelData.word
                                                    + (modelData.roman.length
                                                       ? " · " + modelData.roman : "")
                                               Accessible.description: qsTr("%1 is %2. Press to copy.")
                                                   .arg(modelData.value).arg(modelData.word)
                                               onTapped: Translator.copyText(modelData.word) } }
                                    GlassButton { label: qsTr("Copy roman")
                                        visible: win.roman.length > 0 && win.toLang !== "en"
                                        onClicked: Translator.copyText(win.roman) } } } } }
                    // Word-by-word breakdown: tap a row to copy
                    // that gloss; unknown words say so.
                    Column { width: parent.width; spacing: 8
                             visible: win.section === "translate" && win.wordBreakdown.length > 0
                        SectionLabel { text: qsTr("Word by word") }
                        Flow { width: parent.width; spacing: 8
                               layoutDirection: Qt.application.layoutDirection
                            Repeater { model: win.wordBreakdown
                                Chip { required property var modelData
                                       copyChip: true
                                       // Unknown gloss: nothing to
                                       // copy, so not a button.
                                       enabled: modelData.known === true
                                       label: modelData.source
                                       sub: modelData.known
                                            ? modelData.target
                                              + (modelData.custom
                                                 ? qsTr(" · my glossary") : "")
                                              + (modelData.ipa
                                                 ? " · /" + modelData.ipa + "/" : "")
                                              + (modelData.derived
                                                 ? qsTr(" · via %1").arg(modelData.root || "")
                                                 : "")
                                              + (modelData.roman && win.toLang !== "en"
                                                 ? " · " + modelData.roman : "")
                                            : qsTr("unknown")
                                       Accessible.description: modelData.known
                                           ? qsTr("%1: %2.%3 Press to copy.")
                                                 .arg(modelData.source)
                                                 .arg(modelData.target)
                                                 .arg(modelData.alternatives
                                                      && modelData.alternatives.length
                                                      ? qsTr(" Also: %1.")
                                                            .arg(modelData.alternatives.join(", "))
                                                      : "")
                                           : qsTr("%1 is not in the dictionary.")
                                                 .arg(modelData.source)
                                       onTapped: {
                                           if (modelData.known)
                                               Translator.copyText(
                                                   modelData.target) } } } } }
                    // suggestions
                    Flow { width: parent.width; spacing: 8
                           layoutDirection: Qt.application.layoutDirection
                          visible: height > 1; clip: true
                          height: win.section === "translate"
                                  && win.suggestions.length > 0
                                  ? implicitHeight : 0
                          opacity: win.suggestions.length > 0 ? 1 : 0
                          Behavior on height { NumberAnimation {
                              duration: Theme.reduceMotion ? 0 : Theme.springMs
                              easing.type: Easing.OutCubic } }
                          Behavior on opacity { NumberAnimation {
                              duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
                        Text { text: qsTr("Did you mean"); color: Theme.muted
                               font.family: Theme.font; font.pixelSize: Theme.callout
                               height: 30
                               verticalAlignment: Text.AlignVCenter }
                        Repeater { model: win.suggestions
                            Chip { required property var modelData
                                   label: modelData.word; sub: modelData.gloss
                                   onTapped: {
                                       var t = input.text.replace(/\S+$/, modelData.word + " ")
                                       input.text = t; win.run(); input.forceActiveFocus() } } } }
                    // did-you-mean fixes for unknown words
                    Flow { width: parent.width; spacing: 8
                           layoutDirection: Qt.application.layoutDirection
                          visible: height > 1; clip: true
                          height: win.section === "translate"
                                  && win.unknownFixes.length > 0
                                  ? implicitHeight : 0
                          opacity: win.unknownFixes.length > 0 ? 1 : 0
                          Behavior on height { NumberAnimation {
                              duration: Theme.reduceMotion ? 0 : Theme.springMs
                              easing.type: Easing.OutCubic } }
                          Behavior on opacity { NumberAnimation {
                              duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
                        Text { text: qsTr("Unknown — did you mean")
                               color: Theme.muted
                               font.family: Theme.font; font.pixelSize: Theme.callout
                               height: 30
                               verticalAlignment: Text.AlignVCenter }
                        Repeater { model: win.unknownFixes
                            Chip { required property var modelData
                                   label: win.stripCore(modelData.source)
                                          + win.chipArrow() + modelData.word
                                   sub: modelData.gloss
                                   onTapped: win.applyFix(modelData.source,
                                                          modelData.word) } } }
                    // Stored example sentence for a single known
                    // word; tapping loads it for translation.
                    Flow { width: parent.width; spacing: 8
                           layoutDirection: Qt.application.layoutDirection
                           visible: win.section === "translate" && win.example.en !== undefined
                        Text { text: qsTr("Example"); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.callout
                               height: 30
                               verticalAlignment: Text.AlignVCenter }
                        Chip { label: win.example.en || ""
                               sub: win.toLang === "mr"
                                    ? (win.example.mr || "")
                                    : (win.example.hi || "")
                               Accessible.description: qsTr("Example sentence: %1 Press to translate it.")
                                   .arg(win.example.en || "")
                               onTapped: {
                                   win.section = "translate"
                                   win.fromLang = "en"
                                   if (win.toLang === "en") win.toLang = "hi"
                                   win.persistPair()
                                   input.text = win.example.en
                                   win.run(); input.forceActiveFocus() } } }
                    // Stored grammar forms for a single word:
                    // verb base/past/participle/-ing/third or
                    // adjective comparative/superlative. Tap a
                    // form to translate it.
                    Flow { width: parent.width; spacing: 8
                           layoutDirection: Qt.application.layoutDirection
                           visible: win.section === "translate" && win.grammar.known === true
                        Text { text: win.grammar.past !== undefined
                                     ? qsTr("Verb forms")
                                     : qsTr("Adjective forms")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout
                               height: 30
                               verticalAlignment: Text.AlignVCenter }
                        Repeater { model: win.grammar.past !== undefined
                                ? [win.grammar.base, win.grammar.past,
                                   win.grammar.participle,
                                   win.grammar.ing, win.grammar.third]
                                : [win.grammar.base,
                                   win.grammar.comparative,
                                   win.grammar.superlative]
                            Chip { required property string modelData
                                   label: modelData
                                   sub: modelData === win.grammar.base
                                        ? (win.toLang === "mr"
                                           ? win.grammar.mr
                                           : win.grammar.hi) : ""
                                   Accessible.description: qsTr("%1. Press to translate it.").arg(modelData)
                                   onTapped: { input.text = modelData
                                               win.run()
                                               input.forceActiveFocus() } } } }
                    // Stored antonym + synonyms for a single
                    // English word; tap to translate that word.
                    Flow { width: parent.width; spacing: 8
                           layoutDirection: Qt.application.layoutDirection
                           visible: win.section === "translate" && (win.antonym.known === true
                                    || win.synonyms.length > 0)
                        Text { text: qsTr("Opposite / similar")
                               color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.callout
                               height: 30
                               verticalAlignment: Text.AlignVCenter }
                        Chip { visible: win.antonym.known === true
                               label: Qt.application.layoutDirection === Qt.RightToLeft
                                    ? qsTr("%1 ≠").arg(win.antonym.antonym || "")
                                    : qsTr("≠ %1").arg(win.antonym.antonym || "")
                               sub: win.toLang === "mr"
                                    ? (win.antonym.mr || "")
                                    : (win.antonym.hi || "")
                               Accessible.description: qsTr("Opposite of %1 is %2. Press to translate it.")
                                   .arg(win.antonym.word || "")
                                   .arg(win.antonym.antonym || "")
                               onTapped: { input.text = win.antonym.antonym
                                           win.run()
                                           input.forceActiveFocus() } }
                        Repeater { model: win.synonyms
                            Chip { required property var modelData
                                   label: Qt.application.layoutDirection === Qt.RightToLeft
                                          ? qsTr("%1 ≈").arg(modelData.en)
                                          : qsTr("≈ %1").arg(modelData.en)
                                   sub: win.toLang === "mr"
                                        ? modelData.mr : modelData.hi
                                   Accessible.description: qsTr("Similar word %1. Press to translate it.")
                                       .arg(modelData.en)
                                   onTapped: { input.text = modelData.en
                                               win.run()
                                               input.forceActiveFocus() } } } }
                    // Negation helper: the source contains a
                    // negation marker; the target words are the
                    // stored dictionary forms (tap to copy). The
                    // sentence itself is never rewritten.
                    Flow { width: parent.width; spacing: 8
                           layoutDirection: Qt.application.layoutDirection
                           visible: win.section === "translate" && win.negation.negated === true
                        Text { text: qsTr("Negation (%1) in %2")
                                     .arg((win.negation.markers || []).join(", "))
                                     .arg(win.langName(win.toLang))
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout
                               height: 30
                               verticalAlignment: Text.AlignVCenter }
                        Repeater { model: win.negation.words || []
                            Chip { required property var modelData
                                   copyChip: true
                                   label: modelData.form
                                   sub: modelData.en
                                        + (modelData.roman
                                           ? " · " + modelData.roman : "")
                                   Accessible.description: qsTr("%1 means %2. Press to copy.").arg(modelData.form).arg(modelData.en)
                                   onTapped: Translator.copyText(modelData.form) } } }
                    // The third language too, from translateAll:
                    // tap to make it the target.
                    Flow { width: parent.width; spacing: 8
                           layoutDirection: Qt.application.layoutDirection
                           visible: win.section === "translate"
                                    && win.alsoOther.lang !== undefined
                                    && input.text.trim().length > 0
                        Text { text: qsTr("Also in %1")
                                   .arg(win.langName(win.alsoOther.lang || ""))
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout; height: 30
                               verticalAlignment: Text.AlignVCenter }
                        Chip { label: win.alsoOther.result || ""
                               sub: win.alsoOther.roman || ""
                               Accessible.description: qsTr("%1: %2. Press to switch the target language.")
                                   .arg(win.langName(win.alsoOther.lang || ""))
                                   .arg(win.alsoOther.result || "")
                               onTapped: win.setTo(win.alsoOther.lang) } }
                    // Unknown words, deduplicated: tap one to add
                    // it to My glossary (fields prefilled).
                    Flow { width: parent.width; spacing: 8
                           layoutDirection: Qt.application.layoutDirection
                           visible: win.section === "translate" && win.unknowns.length > 0
                        Text { text: qsTr("Not in dictionary — add to glossary")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout; height: 30
                               verticalAlignment: Text.AlignVCenter }
                        Repeater { model: win.unknowns
                            Chip { required property var modelData
                                   label: modelData.word
                                          + (modelData.count > 1
                                             ? " ×" + modelData.count : "")
                                   sub: qsTr("add")
                                   Accessible.description: qsTr("%1 is not in the dictionary. Press to add it to your glossary.")
                                       .arg(modelData.word)
                                   onTapped: {
                                       if (win.fromLang === "en")
                                           glossEn.text = modelData.word
                                       else if (win.fromLang === "hi")
                                           glossHi.text = modelData.word
                                       else
                                           glossMr.text = modelData.word
                                       win.section = "dictionary"
                                       glossEn.forceActiveFocus() } } } }
                    // Tools: file import/export, clipboard watch,
                    // flashcards. All local; nothing leaves the
                    // device except into a file the user picks.
                    Column { width: parent.width; spacing: 8
                             visible: win.section === "tools"
                        SectionLabel { text: qsTr("Tools") }
                        Flow { width: parent.width; spacing: 8
                               layoutDirection: Qt.application.layoutDirection
                            GlassButton { id: toolsImportBtn; label: qsTr("Import text…")
                                onClicked: win.openImport("text") }
                            GlassButton {
                                label: Translator.clipboardWatch
                                    ? qsTr("Watching clipboard — stop")
                                    : qsTr("Watch clipboard")
                                onClicked: Translator.setClipboardWatch(
                                               !Translator.clipboardWatch) }
                            GlassButton { label: qsTr("Export history…")
                                enabled: Translator.history.length > 0
                                onClicked: win.openExport(
                                    Translator.exportList("history"),
                                    "translate-history.txt") }
                            GlassButton { label: qsTr("Pane text A−")
                                enabled: Translator.paneFontSize > 14
                                onClicked: Translator.setPaneFontSize(
                                    Translator.paneFontSize - 2) }
                            GlassButton { label: qsTr("Pane text A+")
                                enabled: Translator.paneFontSize < 28
                                onClicked: Translator.setPaneFontSize(
                                    Translator.paneFontSize + 2) }
                            GlassButton { label: qsTr("Undo clear")
                                visible: Translator.canUndoClear
                                onClicked: Translator.undoClear() }
                            GlassButton { label: qsTr("Export favourites…")
                                enabled: Translator.favourites.length > 0
                                onClicked: win.openExport(
                                    Translator.exportList("favourites"),
                                    "translate-favourites.txt") }
                            GlassButton { label: qsTr("Export flashcards…")
                                enabled: Translator.favourites.length > 0
                                onClicked: win.openExport(
                                    Translator.exportFlashcards(),
                                    "translate-flashcards.tsv") }
                            GlassButton {
                                label: qsTr("Copy result, Devanagari digits")
                                visible: win.toLang !== "en"
                                         && /[0-9]/.test(win.result)
                                onClicked: Translator.copyText(
                                    Translator.convertDigits(
                                        win.result, true)) }
                            GlassButton {
                                label: qsTr("Flashcards (%1 due)")
                                    .arg(Translator.flashcardStats().due)
                                enabled: Translator.favourites.length > 0
                                onClicked: win.startFlashcards() }
                            GlassButton {
                                label: qsTr("Quiz हिंदी %1 English").arg(win.arrow())
                                onClicked: win.startQuiz("hi") }
                            GlassButton {
                                label: qsTr("Quiz मराठी %1 English").arg(win.arrow())
                                onClicked: win.startQuiz("mr") } }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               visible: Translator.clipboardWatch
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: qsTr("Clipboard watch is on: text you copy in other apps loads here as the source. Copies made in Translate itself are ignored.") } }
                    // Flashcards: Leitner review over favourites,
                    // due first. Grading reschedules the card.
                    Column { width: parent.width; spacing: 8
                             visible: win.section === "practice"
                                      && (win.flashActive
                                          || Translator.favourites.length > 0)
                        SectionLabel { text: qsTr("Flashcards") }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               visible: !win.flashActive
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: { var fs = Translator.flashcardStats()
                                       return qsTr("%1 favourite(s), %2 due for review, %3 learned. Start from Tools or View ▸ Flashcards.")
                                           .arg(fs.total).arg(fs.due)
                                           .arg(fs.learned)
                                           + (fs.reviews > 0
                                              ? qsTr(" %1 reviews, %2% known, streak %3 day(s) (best %4).")
                                                    .arg(fs.reviews)
                                                    .arg(fs.accuracy)
                                                    .arg(fs.streak)
                                                    .arg(fs.bestStreak)
                                              : "")
                                           + (fs.due === 0 && fs.nextDue > 0
                                              ? qsTr(" Next review %1.")
                                                    .arg(Qt.formatDateTime(
                                                        new Date(fs.nextDue),
                                                        Qt.locale().dateTimeFormat(Locale.ShortFormat)))
                                              : "") } }
                        Column { width: parent.width; spacing: 8
                                 visible: win.flashActive
                                          && win.flashIndex < win.flashQueue.length
                            Text { width: parent.width; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   Accessible.role: Accessible.StaticText; Accessible.name: text
                                   text: qsTr("Card %1 of %2 · box %3")
                                       .arg(win.flashIndex + 1)
                                       .arg(win.flashQueue.length)
                                       .arg(win.flashQueue[win.flashIndex]
                                                ? win.flashQueue[win.flashIndex].box
                                                : 0) }
                            Text { width: parent.width; wrapMode: Text.Wrap
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: 20
                                   Accessible.role: Accessible.StaticText
                                   Accessible.name: text
                                   text: win.flashQueue[win.flashIndex]
                                       ? win.flashQueue[win.flashIndex].source
                                       : "" }
                            Text { width: parent.width; wrapMode: Text.Wrap
                                   visible: win.flashRevealed
                                   color: Theme.accentText; font.family: Theme.font
                                   font.pixelSize: 20
                                   Accessible.role: Accessible.StaticText
                                   Accessible.name: text
                                   text: win.flashQueue[win.flashIndex]
                                       ? win.flashQueue[win.flashIndex].target
                                       : "" }
                            Flow { width: parent.width; spacing: 8
                                   layoutDirection: Qt.application.layoutDirection
                                GlassButton { id: flashRevealBtn; label: qsTr("Reveal")
                                    visible: !win.flashRevealed
                                    onClicked: { win.flashRevealed = true; Qt.callLater(function() { flashKnewBtn.forceActiveFocus() }) } }
                                GlassButton { id: flashKnewBtn; label: qsTr("I knew it")
                                    visible: win.flashRevealed
                                    onClicked: win.gradeFlash(true) }
                                GlassButton { label: qsTr("Hard")
                                    visible: win.flashRevealed
                                    onClicked: win.gradeFlashQuality(1) }
                                GlassButton { label: qsTr("Not yet")
                                    visible: win.flashRevealed
                                    onClicked: win.gradeFlash(false) }
                                GlassButton { label: qsTr("Reset progress")
                                    danger: true
                                    onClicked: { Translator.resetFlashcards()
                                                 win.flashActive = false } }
                                GlassButton { label: qsTr("End review")
                                    onClicked: win.flashActive = false } } } }
                    // Reverse quiz: stored gloss prompt, four
                    // stored English options, one right answer.
                    Column { width: parent.width; spacing: 8
                             visible: win.section === "practice"
                                      && win.quiz.prompt !== undefined
                        SectionLabel { text: qsTr("Quiz — %1 to English")
                                           .arg(win.langName(win.quizLang)) }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: win.quizTotal > 0
                                   ? qsTr("Score %1 of %2.").arg(win.quizScore)
                                         .arg(win.quizTotal)
                                   : qsTr("Which English word means this?") }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 20
                               Accessible.role: Accessible.StaticText
                               Accessible.name: text
                               text: (win.quiz.prompt || "")
                                     + (win.quiz.roman
                                        ? "  ·  " + win.quiz.roman : "") }
                        Flow { width: parent.width; spacing: 8
                               layoutDirection: Qt.application.layoutDirection
                            Repeater { model: win.quiz.options || []
                                Chip { required property string modelData
                                       required property int index
                                       label: modelData
                                       sub: win.quizPicked < 0 ? ""
                                            : index === win.quiz.answer
                                              ? qsTr("correct")
                                              : index === win.quizPicked
                                                ? qsTr("not this one") : ""
                                       enabled: win.quizPicked < 0
                                       Accessible.description: win.quizPicked < 0 ? qsTr("Option %1. Press to answer.").arg(modelData) : index === win.quiz.answer ? qsTr("Option %1, correct.").arg(modelData) : index === win.quizPicked ? qsTr("Option %1, not this one.").arg(modelData) : qsTr("Option %1.").arg(modelData)
                                       onTapped: win.pickQuiz(index) } } }
                        Flow { width: parent.width; spacing: 8
                               layoutDirection: Qt.application.layoutDirection
                            GlassButton { id: quizNextBtn; label: qsTr("Next question")
                                visible: win.quizPicked >= 0
                                onClicked: win.nextQuiz() }
                            GlassButton { id: quizEndBtn; label: qsTr("End quiz")
                                onClicked: { win.quiz = ({})
                                             win.quizPicked = -1 } } } }
                    // Word of the day (deterministic, stored
                    // entries only) plus a shuffled practice word.
                    Column { width: parent.width; spacing: 8
                             visible: win.section === "practice"
                        SectionLabel { text: qsTr("Word of the day") }
                        Flow { width: parent.width; spacing: 8
                               layoutDirection: Qt.application.layoutDirection
                            Chip { label: win.wordDay.en || ""
                                   sub: (win.wordDay.hi || "")
                                        + (win.wordDay.roman
                                           ? " · " + win.wordDay.roman : "")
                                        + (win.wordDay.mr
                                           && win.wordDay.mr !== win.wordDay.hi
                                           ? " · " + win.wordDay.mr : "")
                                   Accessible.description: qsTr("Word of the day: %1, Hindi %2, Marathi %3. Press to translate it.")
                                       .arg(win.wordDay.en || "")
                                       .arg(win.wordDay.hi || "")
                                       .arg(win.wordDay.mr || "")
                                   onTapped: win.loadEntry(win.wordDay) }
                            GlassButton { id: shuffleBtn; label: qsTr("Shuffle a word")
                                onClicked: win.practice =
                                    Translator.randomEntry(Date.now()) }
                            Chip { visible: win.practice.en !== undefined
                                   label: win.practice.en || ""
                                   sub: win.practice.hi || ""
                                   Accessible.description: qsTr("Practice word: %1. Press to translate it.")
                                       .arg(win.practice.en || "")
                                   onTapped: win.loadEntry(win.practice) } } }
                    // phrasebook, grouped by situation; every
                    // phrase is a real dictionary entry
                    Column { width: parent.width; spacing: 8
                             visible: win.section === "practice"
                        SectionLabel { text: qsTr("Phrasebook") }
                        Repeater { model: Translator.phrasebookCategories()
                            Column { required property var modelData
                                     width: parent.width; spacing: 6
                                Text { text: modelData.category
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.subhead
                                       font.weight: Font.DemiBold }
                                Flow { width: parent.width; spacing: 8
                                       layoutDirection: Qt.application.layoutDirection
                                    Repeater { model: modelData.phrases
                                        Chip { required property string modelData
                                               label: modelData
                                               onTapped: { win.section = "translate"
                                                           win.fromLang = "en"
                                                           if (win.toLang === "en") win.toLang = "hi"
                                                           win.persistPair()
                                                           input.text = modelData; win.run()
                                                           input.forceActiveFocus() } } } } } } }
                    // Dictionary browser: search every stored entry
                    // by English, Hindi, Marathi or romanisation;
                    // tapping a result loads it into the source
                    // pane (English source, current target kept).
                    Column { width: parent.width; spacing: 8
                             visible: win.section === "dictionary"
                        SectionLabel { text: qsTr("Dictionary") }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: { var ds = Translator.dictionaryStats()
                                       return qsTr("%1 entries (%2 phrases), %3 with a distinct Marathi form, %4 pronunciations, %5 examples, %6 verb tables, %7 adjective tables, %8 antonym pairs — all stored on this device.")
                                           .arg(ds.entries).arg(ds.phrases)
                                           .arg(ds.distinctMarathi)
                                           .arg(ds.ipa).arg(ds.examples)
                                           .arg(ds.verbs).arg(ds.adjectives)
                                           .arg(ds.antonymPairs) } }
                        GlassTextField { id: dictField; width: parent.width
                            placeholder: qsTr("Search the dictionary — English, हिंदी, मराठी or romanised…")
                                .arg(Translator.entryCount)
                            Accessible.name: qsTr("Search dictionary")
                            onTextChanged: {
                                win.dictQuery = text
                                win.dictResults = Translator.searchDictionary(text)
                            }
                            Keys.onEscapePressed: text = "" }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               visible: win.dictQuery.trim().length > 0
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: win.dictResults.length > 0
                                   ? qsTr("%1 match(es) — tap one to translate it")
                                         .arg(win.dictResults.length)
                                   : qsTr("No dictionary entry matches — unknown words are marked, never guessed.") }
                        Flow { width: parent.width; spacing: 8
                               layoutDirection: Qt.application.layoutDirection
                            Repeater { model: win.dictResults
                                Chip { required property var modelData
                                       label: modelData.en
                                       sub: modelData.hi
                                            + (modelData.custom
                                               ? qsTr(" · my glossary") : "")
                                            + (modelData.ipa
                                               ? " · /" + modelData.ipa + "/" : "")
                                            + (modelData.roman.length
                                               ? " · " + modelData.roman : "")
                                            + (modelData.mr !== modelData.hi
                                               ? " · " + modelData.mr : "")
                                       Accessible.description: qsTr("%1: Hindi %2, Marathi %3. Press to translate.")
                                           .arg(modelData.en).arg(modelData.hi)
                                           .arg(modelData.mr)
                                       onTapped: {
                                           win.section = "translate"
                                           win.fromLang = "en"
                                           if (win.toLang === "en") win.toLang = "hi"
                                           win.persistPair()
                                           input.text = modelData.en
                                           win.run(); input.forceActiveFocus()
                                       } } } } }
                    // My glossary: personal entries that override
                    // the bundled dictionary everywhere.
                    Column { width: parent.width; spacing: 8
                             visible: win.section === "dictionary"
                        SectionLabel { live: true; text: qsTr("My glossary (%1)")
                                           .arg(Translator.glossaryCount) }
                        Flow { width: parent.width; spacing: 8
                               layoutDirection: Qt.application.layoutDirection
                            GlassTextField { id: glossEn; width: 180
                                placeholder: qsTr("English")
                                Accessible.name: qsTr("Glossary English word") }
                            GlassTextField { id: glossHi; width: 180
                                placeholder: qsTr("हिंदी")
                                Accessible.name: qsTr("Glossary Hindi meaning") }
                            GlassTextField { id: glossMr; width: 180
                                placeholder: qsTr("मराठी (optional)")
                                Accessible.name: qsTr("Glossary Marathi meaning, optional") }
                            GlassButton { label: qsTr("Add / update")
                                enabled: glossEn.text.trim().length > 0
                                         && (glossHi.text.trim().length > 0
                                             || glossMr.text.trim().length > 0)
                                onClicked: {
                                    if (Translator.addGlossaryEntry(
                                            glossEn.text, glossHi.text, "",
                                            glossMr.text, "")) {
                                        glossEn.text = ""; glossHi.text = ""
                                        glossMr.text = ""; win.run()
                                    } } }
                            GlassButton { label: qsTr("Import…")
                                onClicked: win.openImport("glossary") }
                            GlassButton { label: qsTr("Export…")
                                enabled: Translator.glossaryCount > 0
                                onClicked: win.openExport(
                                    Translator.exportGlossary(),
                                    "translate-glossary.tsv") }
                            GlassButton { label: qsTr("Clear")
                                danger: true
                                enabled: Translator.glossaryCount > 0
                                onClicked: { Translator.clearGlossary()
                                             win.run() } } }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: Translator.glossaryCount > 0
                                   ? qsTr("Your entries win over the bundled dictionary. Tap one to edit it; the × removes it.")
                                   : qsTr("Add your own words and phrases — they override the bundled dictionary and stay on this device.") }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               visible: win.importReport.length > 0
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               Accessible.role: Accessible.StaticText
                               Accessible.name: text
                               text: win.importReport }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               visible: Translator.glossaryCount > 0
                                        && Translator.glossaryIssues().length > 0
                               text: { var _count = Translator.glossaryCount
                                       var issues = Translator.glossaryIssues()
                                       var notes = []
                                       for (var i = 0; i < issues.length
                                            && i < 4; ++i) {
                                           var it = issues[i]
                                           notes.push(it.kind === "overrides-dictionary"
                                               ? qsTr("“%1” overrides the dictionary (%2)")
                                                     .arg(it.en).arg(it.detail)
                                               : qsTr("“%1” shares a gloss with “%2”")
                                                     .arg(it.en).arg(it.detail))
                                       }
                                       return qsTr("Glossary notes: %1")
                                           .arg(notes.join("; ")) } }
                        Flow { width: parent.width; spacing: 8
                               layoutDirection: Qt.application.layoutDirection
                            Repeater { model: Translator.glossary
                                Row { required property var modelData
                                      required property int index
                                      spacing: 2
                                    Chip { label: modelData.en
                                           sub: modelData.hi
                                           Accessible.description: qsTr("%1: %2. Press to edit this glossary entry.")
                                               .arg(modelData.en)
                                               .arg(modelData.hi)
                                           onContextRequested: function(x, y) { win.sideMenuEntry = modelData; glossMenu.openAt(x, y) }
                                           onTapped: {
                                               glossEn.text = modelData.en
                                               glossHi.text = modelData.hi
                                               glossMr.text = modelData.mr
                                               glossEn.forceActiveFocus() } }
                                    GlassIconButton { icon: "x"
                                        label: qsTr("Remove %1 from glossary")
                                            .arg(modelData.en)
                                        onClicked: {
                                            Translator.removeGlossaryEntry(index)
                                            win.run() } } } } } }
                    Row { width: parent.width; spacing: 6
                          visible: Translator.error.length > 0
                        GlassIcon { name: "warning"; width: 15; height: 15
                                    color: Theme.dangerText
                                    anchors.verticalCenter: parent.verticalCenter }
                        Text { width: parent.width - 61; wrapMode: Text.Wrap
                               color: Theme.dangerText; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               Accessible.role: Accessible.StaticText
                               Accessible.name: text
                               text: Translator.error }
                        GlassIconButton { icon: "x"
                            label: qsTr("Dismiss error")
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: Translator.clearError() } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           text: qsTr("English, Hindi and Marathi work offline with the dictionary on this device — unknown words are marked, never guessed. Other languages and Detect language use the online Google Translate service, so that text leaves this device.") }
                } // mainCol: picker + sections are Column children,
                  // not Flickable siblings piled at y=0
            } // mainFlick
            } // main Item (Row stays open for the sidebar)
        // ================= history sidebar (flush right) =================
        Item { id: sidePanel; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; z: 5
               width: win.sideOpen ? 296 : 0; visible: width > 1; clip: true
               Behavior on width { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.sidebarAnimMs; easing.type: Easing.OutCubic } }
            // Flush to the right window edge, divider on the
            // content side (Dec 23: no floating inset panes).
            GlassSidebar { anchors.fill: parent; edge: Qt.application.layoutDirection === Qt.RightToLeft ? "left" : "right"; scrollEdge: true
                Column { anchors.fill: parent; anchors.margins: 12; spacing: 8
                    Row { id: sideHead; width: parent.width; spacing: 8
                        GlassSegmented {
                            label: qsTr("Sidebar section")
id: sideSeg
                            options: [ { label: qsTr("History"), value: "history" },
                                       { label: qsTr("Favourites"), value: "favourites" } ]
                            value: win.sideTab
                            onChanged: function(v) {
                                if (v === win.sideTab) return
                                win.sideTab = v
                                if (!Theme.reduceMotion) {
                                    sideList.opacity = 0.25
                                    sideFade.restart()
                                } } }
                        Item { height: 1
                               width: Math.max(0, sideHead.width - sideSeg.width
                                               - clearGroup.width - 16) }
                        GlassGroup { id: clearGroup
                            GlassIconButton { icon: "trash"
                                label: win.sideTab === "history"
                                       ? qsTr("Clear history")
                                       : qsTr("Clear favourites")
                                enabled: (win.sideTab === "history"
                                          ? Translator.history.length
                                          : Translator.favourites.length) > 0
                                onClicked: clearDialog.open() } } }
                    GlassTextField { id: sideFilterField; width: parent.width
                        placeholder: win.sideTab === "history"
                                     ? qsTr("Search history…")
                                     : qsTr("Search favourites…")
                        Accessible.name: placeholder
                        onTextChanged: win.sideFilter = text
                        Keys.onEscapePressed: text = "" }
                    Item { width: parent.width; height: parent.height - 90
                        EmptyState { anchors.centerIn: parent; width: parent.width
                            visible: sideList.count === 0
                            icon: win.sideFilter.trim().length > 0 ? "search"
                                  : win.sideTab === "history" ? "recents" : "star"
                            title: win.sideFilter.trim().length > 0
                                   ? qsTr("No matches")
                                   : win.sideTab === "history" ? qsTr("No history yet")
                                                               : qsTr("No favourites yet")
                            detail: win.sideFilter.trim().length > 0
                                ? qsTr("Nothing here matches that search.")
                                : win.sideTab === "history"
                                ? qsTr("Translations you pause on are kept here.")
                                : qsTr("Tap the star on a translation to keep it here.") }
                        NumberAnimation { id: sideFade; target: sideList
                            property: "opacity"; to: 1
                            duration: Theme.reduceMotion ? 0 : Theme.fadeMs
                            easing.type: Easing.OutCubic }
                        ListView { id: sideList; anchors.fill: parent; clip: true
                                   spacing: 2
                                   boundsBehavior: Flickable.StopAtBounds
                                   add: Transition { NumberAnimation {
                                       property: "opacity"; from: 0; to: 1
                                       duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
                                   remove: Transition { NumberAnimation {
                                       property: "opacity"; to: 0
                                       duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
                                   displaced: Transition { NumberAnimation {
                                       property: "y"; duration: Theme.reduceMotion ? 0 : Theme.springMs
                                       easing.type: Easing.OutCubic } }
                                   model: win.filteredSide()
                            delegate: Rectangle {
                                id: sideRow
                                required property var modelData
                                required property int index
                                width: sideList.width; height: 62; radius: Theme.radiusRow
                                color: sideArea.containsMouse
                                       || sideRow.activeFocus
                                       ? Theme.selection : "transparent"
                                border.width: sideRow.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                activeFocusOnTab: true
                                // Up/Down/Tab focus must not sit
                                // on a row scrolled out of view.
                                onActiveFocusChanged:
                                    if (activeFocus)
                                        sideList.positionViewAtIndex(
                                            sideRow.index,
                                            ListView.Contain)
                                Keys.onSpacePressed:
                                    win.restore(sideRow.modelData)
                                Keys.onReturnPressed:
                                    win.restore(sideRow.modelData)
                                Keys.onEnterPressed:
                                    win.restore(sideRow.modelData)
                                Keys.onUpPressed: {
                                    var it = sideList.itemAtIndex(
                                        Math.max(0, sideRow.index - 1))
                                    if (it) it.forceActiveFocus() }
                                Keys.onDownPressed: {
                                    var it = sideList.itemAtIndex(Math.min(
                                        sideList.count - 1,
                                        sideRow.index + 1))
                                    if (it) it.forceActiveFocus() }
                                Keys.onDeletePressed:
                                    win.sideTab === "history"
                                    ? Translator.removeHistory(sideRow.modelData.origIndex)
                                    : Translator.removeFavourite(sideRow.modelData.origIndex)
                                scale: sideArea.pressed
                                       && !Theme.reduceMotion
                                       ? 0.99 : 1
                                Behavior on scale { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0
                                              : Theme.pressMs
                                    easing.type: Easing.OutCubic } }
                                Accessible.role: Accessible.ListItem
                                Accessible.focusable: true
                                Accessible.name: sideRow.modelData.source
                                Accessible.description:
                                    sideRow.modelData.target + ". "
                                    + win.langName(sideRow.modelData.from)
                                    + qsTr(" to ")
                                    + win.langName(sideRow.modelData.to)
                                    + qsTr(". Press to restore. Delete removes.")
                                Accessible.onPressAction:
                                    win.restore(sideRow.modelData)
                                Behavior on color { ColorAnimation {
                                    duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
                                Column { anchors.left: parent.left; anchors.leftMargin: 12
                                         anchors.right: parent.right; anchors.rightMargin: 34
                                         anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                    Text { width: parent.width; elide: Text.ElideRight
                                           text: sideRow.modelData.source
                                           color: sideArea.containsMouse
                                                  ? Theme.accentText : Theme.text
                                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                                           font.weight: Font.Medium }
                                    Text { width: parent.width; elide: Text.ElideRight
                                           text: sideRow.modelData.target; color: Theme.muted
                                           font.family: Theme.font; font.pixelSize: Theme.callout }
                                    Text { width: parent.width
                                           elide: Text.ElideRight
                                           text: win.langName(sideRow.modelData.from) + " · "
                                               + win.langName(sideRow.modelData.to)
                                               + (sideRow.modelData.at > 0
                                                  ? " · " + Qt.formatDateTime(
                                                        new Date(sideRow.modelData.at),
                                                        Qt.locale().dateTimeFormat(Locale.ShortFormat))
                                                  : "")
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: Theme.caption } }
                                GlassIconButton {
                                    anchors.right: parent.right; anchors.rightMargin: 2
                                    anchors.top: parent.top; anchors.topMargin: 4
                                    implicitWidth: 28; implicitHeight: 24
                                    icon: "x"
                                    label: qsTr("Remove %1")
                                        .arg(sideRow.modelData.source)
                                    visible: opacity > 0.01
                                    opacity: sideArea.containsMouse
                                             || sideRow.activeFocus
                                             || activeFocus ? 1 : 0
                                    Behavior on opacity { NumberAnimation {
                                        duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
                                    onClicked: win.sideTab === "history"
                                        ? Translator.removeHistory(sideRow.modelData.origIndex)
                                        : Translator.removeFavourite(sideRow.modelData.origIndex) }
                                MouseArea { id: sideArea; anchors.fill: parent
                                            hoverEnabled: true; z: -1
                                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                                            onClicked: mouse => {
                                                if (mouse.button === Qt.RightButton) {
                                                    win.sideMenuEntry = sideRow.modelData
                                                    var pt = sideRow.mapToItem(win.contentItem, mouse.x, mouse.y)
                                                    sideMenu.openAt(pt.x, pt.y)
                                                } else win.restore(sideRow.modelData) } } } } } }
            } }
    }
    GlassScrollBar { target: mainFlick; anchors.right: sidePanel.left; anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight; anchors.bottom: parent.bottom }
    GlassScrollBar { target: sideList; anchors.right: parent.right; anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight + 90; anchors.bottom: parent.bottom; visible: win.sideOpen }
    GlassContextMenu { id: sideMenu; model: [
        { label: qsTr("Restore"), id: "restore" },
        { label: qsTr("Copy translation"), id: "copy" },
        { separator: true },
        { label: qsTr("Remove"), id: "remove", danger: true } ]
        onTriggered: function(index, id) {
            var e = win.sideMenuEntry
            if (id === "restore") win.restore(e)
            else if (id === "copy") Translator.copyText(e.target || "")
            else if (id === "remove") { if (win.sideTab === "history") Translator.removeHistory(e.origIndex); else Translator.removeFavourite(e.origIndex) } } }
    GlassContextMenu { id: glossMenu; model: [
        { label: qsTr("Edit"), id: "edit" },
        { label: qsTr("Copy"), id: "copy" } ]
        onTriggered: function(index, id) {
            var e = win.sideMenuEntry
            if (id === "copy") Translator.copyText(e.hi || "")
            else { glossEn.text = e.en || ""; glossHi.text = e.hi || ""; glossMr.text = e.mr || ""; glossEn.forceActiveFocus() } } }
    GlassDialog { id: clearDialog; destructive: true
                  title: win.sideTab === "history"
                         ? qsTr("Clear history?")
                         : qsTr("Clear favourites?")
                  message: win.sideTab === "history"
                      ? qsTr("All %1 kept translation(s) will be removed from this device. Favourites are not affected.")
                            .arg(Translator.history.length)
                      : qsTr("All %1 favourite(s) will be removed from this device. History is not affected.")
                            .arg(Translator.favourites.length)
                  confirmLabel: win.sideTab === "history"
                                ? qsTr("Clear History")
                                : qsTr("Clear Favourites")
                  onConfirmed: win.sideTab === "history"
                               ? Translator.clearHistory()
                               : Translator.clearFavourites() }
    // Image OCR picker; the read itself runs in the backend and
    // lands via onOcrFinished below, in the language it was read
    // as (the source picker follows if it changed mid-read).
    FileDialog { id: imageDialog
                 title: qsTr("Translate image")
                 nameFilters: [ qsTr("Images (*.png *.jpg *.jpeg *.webp *.bmp *.tif *.tiff *.pnm *.pbm *.pgm *.ppm)"),
                                qsTr("All files (*)") ]
                 onAccepted: Translator.recognizeImage(
                                 String(selectedFile), win.fromLang) }
    FileDialog { id: importDialog
                 title: win.importMode === "glossary"
                     ? qsTr("Import glossary")
                     : win.importMode === "history"
                     ? qsTr("Import history")
                     : win.importMode === "favourites"
                     ? qsTr("Import favourites")
                     : qsTr("Import text")
                 nameFilters: [ qsTr("Text files (*.txt *.tsv *.csv *.md)"),
                                qsTr("All files (*)") ]
                 onAccepted: {
                     var r = Translator.readTextFile(String(selectedFile))
                     if (!r.ok) return
                     if (win.importMode === "glossary") {
                         var rep = Translator.importGlossary(r.text)
                         win.importReport = qsTr("Import: %1 added, %2 updated, %3 skipped.")
                             .arg(rep.added).arg(rep.updated)
                             .arg(rep.skipped)
                             + (rep.duplicates > 0
                                ? qsTr(" %1 duplicate row(s) in the file — the later row won.")
                                      .arg(rep.duplicates) : "")
                             + (rep.problems && rep.problems.length > 0
                                ? qsTr(" First problem: line %1 (%2).")
                                      .arg(rep.problems[0].line)
                                      .arg(rep.problems[0].reason) : "")
                         win.run()
                     } else if (win.importMode === "history"
                                || win.importMode === "favourites") {
                         Translator.importList(win.importMode, r.text)
                         win.sideTab = win.importMode; win.sideOpen = true
                     } else {
                         input.text = r.text; win.run()
                         input.forceActiveFocus()
                     } } }
    FileDialog { id: exportDialog
                 title: qsTr("Export")
                 fileMode: FileDialog.SaveFile
                 onAccepted: Translator.writeTextFile(
                                 String(selectedFile),
                                 win.pendingExport) }
    Connections { target: Translator
                  function onClipboardTextChanged(text) {
                      input.text = text; win.run()
                  }
                  function onOcrFinished(text, lang) {
                      if (lang === win.toLang) win.toLang = win.fromLang
                      win.fromLang = lang; win.persistPair()
                      input.text = text
                      win.run(); input.forceActiveFocus()
                  }
                  // Dictation appends to what is already typed
                  // (unlike OCR, which replaces); the source
                  // picker follows the language actually spoken
                  // if it changed while recording.
                  function onDictationFinished(text, lang) {
                      if (lang === win.toLang) win.toLang = win.fromLang
                      win.fromLang = lang; win.persistPair()
                      var existing = input.text.replace(/\s+$/, "")
                      input.text = existing.length > 0
                          ? existing + " " + text : text
                      win.run(); input.forceActiveFocus(); win.announce(qsTr("Dictation loaded")) } }
    Shortcut { sequence: "Ctrl+Shift+S"; enabled: win.section === "translate" && win.canSwap; onActivated: win.swap() }
    Shortcut { sequence: "Ctrl+L"; onActivated: { win.section = "translate"; input.forceActiveFocus() } }
    Shortcut { sequence: "Ctrl+O"; enabled: Translator.ocrAvailable || Translator.ocrBusy
               onActivated: { win.section = "translate"; if (Translator.ocrBusy) Translator.cancelOcr(); else imageDialog.open() } }
    Shortcut { sequence: "Ctrl+Shift+D"; enabled: Translator.dictationAvailable || Translator.dictationState !== "idle"
               onActivated: { win.section = "translate"; win.dictate() } }
    Shortcut { sequence: "Ctrl+Shift+C"; enabled: win.section === "translate"; onActivated: win.copyResult() }
    Shortcut { sequence: "Ctrl+Shift+F"; enabled: win.section === "translate"; onActivated: win.toggleFav() }
    Shortcut { sequence: "Ctrl+Shift+L"; enabled: win.section === "translate"; onActivated: win.listenTarget() }
    Shortcut { sequence: "Ctrl+Shift+Backspace"; enabled: win.section === "translate"
               onActivated: win.clearInput() }
    Shortcut { sequence: "Ctrl+Shift+V"; enabled: win.section === "translate"
               onActivated: { input.text = Translator.clipboardText()
                              win.run(); input.forceActiveFocus() } }
    Shortcut { sequence: "Ctrl+1"; enabled: win.section === "translate"; onActivated: win.setFrom("en") }
    Shortcut { sequence: "Ctrl+2"; enabled: win.section === "translate"; onActivated: win.setFrom("hi") }
    Shortcut { sequence: "Ctrl+3"; enabled: win.section === "translate"; onActivated: win.setFrom("mr") }
    Shortcut { sequence: "Alt+1"; enabled: win.section === "translate"; onActivated: win.setTo("en") }
    Shortcut { sequence: "Alt+2"; enabled: win.section === "translate"; onActivated: win.setTo("hi") }
    Shortcut { sequence: "Alt+3"; enabled: win.section === "translate"; onActivated: win.setTo("mr") }
    Shortcut { sequence: "Ctrl+Shift+H"
               onActivated: { win.sideTab = "history"; win.sideOpen = true; Qt.callLater(function() { sideFilterField.forceActiveFocus() }) } }
    Shortcut { sequence: "Ctrl+Shift+K"
               onActivated: win.startFlashcards() }
    Shortcut { sequence: "Ctrl+Shift+Q"
               onActivated: win.startQuiz("hi") }
    Shortcut { sequence: "Ctrl+Shift+G"
               onActivated: { win.section = "dictionary"; glossEn.forceActiveFocus() } }
    Shortcut { sequence: "Ctrl+Shift+I"
               onActivated: win.openImport("text") }
    Shortcut { sequence: "Ctrl+="
               onActivated: Translator.setPaneFontSize(
                                Translator.paneFontSize + 2) }
    Shortcut { sequence: "Ctrl+-"
               onActivated: Translator.setPaneFontSize(
                                Translator.paneFontSize - 2) }
    // F2: Ctrl+Z belongs to the focused text field first;
    // undo-clear only when no field is editing.
    Shortcut { sequence: "Ctrl+Z"; enabled: !win.textFieldFocused
               onActivated: Translator.undoClear() }
    Shortcut { sequence: "Ctrl+Shift+E"
               onActivated: win.openExport(
                   Translator.exportFlashcards(),
                   "translate-flashcards.tsv") }
    Shortcut { sequence: "Ctrl+E"
               onActivated: win.openExport(
                   Translator.exportList("favourites"),
                   "translate-favourites.txt") }

    // Open picker must not detach or go stale (batch779 F5):
    // scroll / shortcut pair-change dismisses it (resize and
    // wheel are handled in GlassPopover).
    Connections { target: mainFlick
        function onContentYChanged() {
            if (fromPicker.shown) fromPicker.close()
            if (toPicker.shown) toPicker.close() } }
    Connections { target: win
        function onFromLangChanged() {
            if (fromPicker.shown
                    && fromPicker.current !== win.fromLang)
                fromPicker.close() }
        function onToLangChanged() {
            if (toPicker.shown
                    && toPicker.current !== win.toLang)
                toPicker.close() } }
    LangPicker { id: fromPicker; side: "from"
                 clickAwayHandler: function(x, y) {
                     // Clicking the other pill / swap while open
                     // acts on it instead of being eaten (F2);
                     // own pill falls through = toggle-close.
                     var targets = [swapDisc, toLangBtn]
                     for (var i = 0; i < targets.length; ++i) {
                         var t = targets[i]
                         var p = t.mapToItem(win, 0, 0)
                         if (x >= p.x && x <= p.x + t.width
                                 && y >= p.y && y <= p.y + t.height) {
                             if (t === swapDisc) { fromPicker.suppressFocusReturn = true; toPicker.suppressFocusReturn = true; win.swap() }
                             else if (t === fromLangBtn)
                                 Qt.callLater(function() {
                                     fromPicker.openPicker(
                                         fromLangBtn, win.fromLang, "") })
                             else Qt.callLater(function() {
                                     toPicker.openPicker(
                                         toLangBtn, win.toLang, "") })
                             return true } }
                     return false }
                 onPicked: function(code) { win.setFrom(code)
                                            input.forceActiveFocus() } }
    LangPicker { id: toPicker; side: "to"
                 clickAwayHandler: function(x, y) {
                     // Clicking the other pill / swap while open
                     // acts on it instead of being eaten (F2);
                     // own pill falls through = toggle-close.
                     var targets = [fromLangBtn, swapDisc]
                     for (var i = 0; i < targets.length; ++i) {
                         var t = targets[i]
                         var p = t.mapToItem(win, 0, 0)
                         if (x >= p.x && x <= p.x + t.width
                                 && y >= p.y && y <= p.y + t.height) {
                             if (t === swapDisc) { fromPicker.suppressFocusReturn = true; toPicker.suppressFocusReturn = true; win.swap() }
                             else if (t === fromLangBtn)
                                 Qt.callLater(function() {
                                     fromPicker.openPicker(
                                         fromLangBtn, win.fromLang, "") })
                             else Qt.callLater(function() {
                                     toPicker.openPicker(
                                         toLangBtn, win.toLang, "") })
                             return true } }
                     return false }
                 onPicked: function(code) { win.setTo(code)
                                            input.forceActiveFocus() } }
}
