pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import QtQuick.Dialogs
import GlassUI
import GlassTranslate
// Translate — Tahoe grammar: transparent unified toolbar, segmented
// language pickers around a swap disc, source/target panes as grouped
// inset cards with icon-capsule actions, floating glass history /
// favourites sidebar. Offline English / Hindi / Marathi dictionary
// (word and phrase lookup, honestly labelled: not sentence machine
// translation). Image OCR (file picker or drop on the source pane)
// reads still images through the system tesseract into the source
// pane; dictation records the microphone with pw-record and
// transcribes on-device with whisper-cli + a ggml model,
// appending to the source pane. The dictionary browser searches
// every stored entry by English, Hindi, Marathi or romanisation.
// No network is used, ever.
// Original design.
GlassWindow {
    id: win
    width: 1080; height: 690; minimumWidth: 820; minimumHeight: 540; visible: true; title: qsTr("Translate")
    appId: "org.glassos.Translate"; appName: qsTr("Translate")
    // Clear History already has its destructive GlassDialog confirm
    // (clearDialog below); no second surface is forced.
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("History"), action: "app:history" },
            { label: qsTr("Favourites"), action: "app:favourites" },
            { sep: true },
            { label: qsTr("Translate Image…"), action: "app:from-image" },
            { label: qsTr("Clear History…"), action: "app:clear-history" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" },
            { sep: true },
            { label: qsTr("Dictate"), action: "app:dictate" },
            { sep: true },
            { label: qsTr("Copy Translation"), action: "app:copy-translation" },
            { label: qsTr("Copy Both"), action: "app:copy-both" },
            { label: qsTr("Favourite Translation"), action: "app:favourite" },
            { label: qsTr("Clear Input"), action: "app:clear-input" } ] },
        { title: qsTr("View"), items: [
            { label: qsTr("Swap Languages"), action: "app:swap" },
            { sep: true },
            { label: qsTr("Listen to Source"), action: "app:listen-source" },
            { label: qsTr("Listen to Translation"), action: "app:listen-target" },
            { label: qsTr("Stop Speaking"), action: "app:stop-speaking" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Translate"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "history") win.sideTab = "history"
        else if (actionId === "favourites") win.sideTab = "favourites"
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
    property string sideFilter: "" // history/favourites search
    property string dictQuery: ""
    property string sideTab: "history"
    property bool copied: false
    property real swapRot: 0 // swap disc spins a half-turn per swap
    readonly property var langOptions: [
        { label: qsTr("English"), value: "en" },
        { label: "हिंदी", value: "hi" },
        { label: "मराठी", value: "mr" } ]
    function langName(code) {
        return code === "hi" ? qsTr("Hindi") : code === "mr" ? qsTr("Marathi")
             : qsTr("English")
    }
    function esc(t) {
        return String(t).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
    }
    function run() {
        var r = Translator.translateEx(input.text, win.fromLang, win.toLang)
        win.result = r.result; win.roman = r.roman
        win.sourceRoman = r.sourceRoman || ""
        win.wordBreakdown = r.words || []
        win.numberWords = r.numberWords || []
        var det = Translator.detectLanguage(input.text)
        win.detectedLang = det.confident ? det.lang : ""
        win.known = r.known; win.total = r.total
        win.derived = r.derived || 0
        var parts = []
        for (var i = 0; i < r.words.length; ++i) {
            var w = r.words[i]
            parts.push(!w.known
                ? "<font color=\"#e5484d\"><u>" + win.esc(w.target) + "</u></font>"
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
        if (code === win.toLang) win.toLang = win.fromLang
        win.fromLang = code; win.persistPair(); win.run(); win.fadeResult()
    }
    function setTo(code) {
        if (code === win.fromLang) win.fromLang = win.toLang
        win.toLang = code; win.persistPair(); win.run(); win.fadeResult()
    }
    function swap() {
        win.swapRot += 180
        var t = win.fromLang; win.fromLang = win.toLang; win.toLang = t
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
        win.copied = true; copiedTimer.restart()
    }
    function copyBoth() {
        var block = Translator.shareText(input.text.trim(), win.result,
                                         win.fromLang, win.toLang,
                                         win.roman)
        if (block.length > 0) Translator.copyText(block)
    }
    function toggleFav() {
        if (input.text.trim().length === 0 || win.known === 0) return
        Translator.toggleFavourite(input.text.trim(), win.result,
                                   win.fromLang, win.toLang)
    }
    function clearInput() {
        input.text = ""; win.run(); input.forceActiveFocus()
    }
    // Sidebar rows with their original index, so removing a
    // filtered row removes the right entry.
    function filteredSide() {
        var rows = win.sideTab === "history" ? Translator.history
                                             : Translator.favourites
        var q = win.sideFilter.trim().toLowerCase()
        var out = []
        for (var i = 0; i < rows.length; ++i) {
            if (q.length > 0
                && rows[i].source.toLowerCase().indexOf(q) < 0
                && rows[i].target.toLowerCase().indexOf(q) < 0) continue
            out.push({ source: rows[i].source, target: rows[i].target,
                       from: rows[i].from, to: rows[i].to,
                       at: rows[i].at || 0, origIndex: i })
        }
        return out
    }
    Timer { id: historyTimer; interval: 1400
            onTriggered: Translator.recordHistory(input.text.trim(), win.result,
                                                 win.fromLang, win.toLang) }
    Timer { id: copiedTimer; interval: 1600; onTriggered: win.copied = false }

    component Chip: Rectangle {
        id: chip
        property string label: ""; property string sub: ""
        signal tapped()
        width: Math.min(chipText.implicitWidth + 22, 280)
        height: 30; radius: 15
        objectName: "localFocus"
        activeFocusOnTab: true
        Keys.onSpacePressed: chip.tapped()
        Keys.onReturnPressed: chip.tapped()
        Keys.onEnterPressed: chip.tapped() // keypad Enter
        Accessible.role: Accessible.Button
        Accessible.name: chip.label
        Accessible.description: chip.sub
        Accessible.focusable: true
        Accessible.onPressAction: chip.tapped()
        color: chipArea.containsMouse ? Theme.selection : Theme.grouped
        border.width: chip.activeFocus ? 2 : 1
        border.color: chip.activeFocus ? Theme.accent : Theme.separator
        scale: chipArea.pressed && !Theme.reduceMotion ? Theme.pressScale : 1
        Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        Text { id: chipText; anchors.centerIn: parent
               width: parent.width - 22; elide: Text.ElideRight
               horizontalAlignment: Text.AlignHCenter
               text: chip.sub.length ? chip.label + "  ·  " + chip.sub : chip.label
               color: Theme.text; font.family: Theme.font
               font.pixelSize: Theme.callout }
        MouseArea { id: chipArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: { chip.forceActiveFocus(); chip.tapped() } }
    }
    component SectionLabel: Text {
        color: Theme.muted; font.family: Theme.font
        font.pixelSize: Theme.subhead; font.weight: Font.DemiBold
    }

    // Pure content ground (white light / near-black dark); glass is
    // chrome only — floating sidebar + toolbar capsules float over it.
    Rectangle { anchors.fill: parent; z: -2
                radius: win.chromeActive ? Theme.windowRadius : 0
                color: Theme.contentGlass }

    // ================= unified toolbar =================
    GlassToolbar {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 20
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Column { anchors.left: parent.left; anchors.leftMargin: 96
                 anchors.verticalCenter: parent.verticalCenter; spacing: 0
            Text { text: qsTr("Translate"); color: Theme.text
                   width: 180; elide: Text.ElideRight
                   font.family: Theme.font; font.pixelSize: Theme.title3
                   font.weight: Font.DemiBold }
            Text { text: qsTr("Offline dictionary")
                   width: 180; elide: Text.ElideRight
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead } }
        GlassGroup { anchors.right: parent.right; anchors.rightMargin: 20
                     anchors.verticalCenter: parent.verticalCenter
            GlassIconButton { icon: "recents"; label: qsTr("History")
                selected: win.sideTab === "history"
                onClicked: win.sideTab = "history" }
            GlassIconButton { icon: "star"; label: qsTr("Favourites")
                selected: win.sideTab === "favourites"
                onClicked: win.sideTab = "favourites" } }
    }

    Row {
        anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        // ================= main =================
        Item {
            width: parent.width - 296; height: parent.height
            Flickable { anchors.fill: parent; clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        contentHeight: mainCol.implicitHeight + 34
                Column { id: mainCol
                         x: Theme.pageMargin; y: 16
                         width: parent.width - Theme.pageMargin * 2
                         spacing: 16
                    // language bar: segmented pickers + swap disc
                    Item { width: parent.width; height: 40
                        // Segmented minimum (284) x2 + swap would
                        // overlap at the 820 minimum window; cap
                        // each picker to half the bar (labels elide
                        // inside their cells instead of colliding).
                        GlassSegmented { anchors.left: parent.left
                                         anchors.verticalCenter: parent.verticalCenter
                                         width: Math.min(implicitWidth,
                                             (parent.width - 56) / 2)
                            options: win.langOptions; value: win.fromLang
                            onChanged: function(v) { win.setFrom(v) } }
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
                                    color: swapArea.containsMouse
                                           ? Qt.lighter(Theme.accent, 1.12)
                                           : Theme.accent
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.hoverMs } }
                                    activeFocusOnTab: true
                                    Keys.onSpacePressed: win.swap()
                                    Keys.onReturnPressed: win.swap()
                                    Keys.onEnterPressed: win.swap()
                                    scale: swapArea.pressed && !Theme.reduceMotion ? Theme.pressScale : 1
                                    Behavior on scale { NumberAnimation {
                                        duration: Theme.reduceMotion ? 0
                                                  : Theme.pressMs
                                        easing.type: Easing.OutCubic } }
                            Rectangle { anchors.fill: parent; radius: 20
                                        color: "white"
                                        opacity: swapArea.containsMouse ? 0.14 : 0
                                        Behavior on opacity { NumberAnimation {
                                            duration: Theme.fadeMs } } }
                            Rectangle { anchors.centerIn: parent
                                        width: 46; height: 46; radius: 23
                                        color: "transparent"
                                        visible: swapDisc.activeFocus
                                        border.width: 2
                                        border.color: Theme.accent }
                            GlassIcon { anchors.centerIn: parent
                                        name: "shuffle"
                                        rotation: win.swapRot
                                        Behavior on rotation { NumberAnimation {
                                            duration: Theme.springMs
                                            easing.type: Easing.OutCubic } }
                                        width: 19; height: 19; color: Theme.accentInk }
                            MouseArea { id: swapArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: win.swap() }
                            Accessible.role: Accessible.Button
                            Accessible.focusable: true
                            Accessible.name: qsTr("Swap languages")
                            Accessible.description: qsTr("%1 to %2")
                                .arg(win.langName(win.fromLang))
                                .arg(win.langName(win.toLang))
                            Accessible.onPressAction: win.swap() }
                        GlassSegmented { anchors.right: parent.right
                                         anchors.verticalCenter: parent.verticalCenter
                                         width: Math.min(implicitWidth,
                                             (parent.width - 56) / 2)
                            options: win.langOptions; value: win.toLang
                            onChanged: function(v) { win.setTo(v) } } }
                    // Recent language pairs (persisted), one tap
                    // back; the current pair is not repeated.
                    Flow { width: parent.width; spacing: 8
                           visible: Translator.recentPairs.length > 1
                        Text { text: qsTr("Recent"); color: Theme.muted
                               font.family: Theme.font; font.pixelSize: Theme.callout
                               height: 30
                               verticalAlignment: Text.AlignVCenter }
                        Repeater { model: Translator.recentPairs
                            Chip { required property var modelData
                                   visible: !(modelData.from === win.fromLang
                                              && modelData.to === win.toLang)
                                   label: win.langName(modelData.from) + " → "
                                          + win.langName(modelData.to)
                                   onTapped: {
                                       win.fromLang = modelData.from
                                       win.toLang = modelData.to
                                       win.persistPair(); win.run()
                                       win.fadeResult()
                                       input.forceActiveFocus() } } } }
                    // panes as grouped inset cards
                    Row { id: paneRow; width: parent.width; spacing: 12
                          height: Math.max(258, sourceCol.implicitHeight + 32,
                                           targetCol.implicitHeight + 32)
                        GlassPanel { width: (parent.width - 12) / 2; height: paneRow.height
                                     radius: Theme.radiusCard
                                     color: Theme.reduceTransparency
                                            ? Theme.glass : Theme.grouped
                                     border.width: 1; border.color: Theme.separator
                            Column { id: sourceCol; anchors.fill: parent
                                     anchors.margins: 16; spacing: 8
                                Row { width: parent.width; spacing: 8
                                    Text { id: fromTitle
                                           text: win.langName(win.fromLang)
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
                                            icon: Translator.speaking
                                                  && Translator.speakingSide === "source"
                                                  ? "stop" : "sound"
                                            label: Translator.speaking
                                                   && Translator.speakingSide === "source"
                                                   ? qsTr("Stop speaking")
                                                   : qsTr("Listen")
                                            selected: Translator.speaking
                                                      && Translator.speakingSide === "source"
                                            enabled: input.text.trim().length > 0
                                                     || (Translator.speaking
                                                         && Translator.speakingSide === "source")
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
                                Item { width: parent.width; height: 124
                                    Flickable { id: inputFlick
                                        anchors.fill: parent; clip: true
                                        boundsBehavior: Flickable.StopAtBounds
                                        contentHeight: Math.max(height,
                                            input.implicitHeight)
                                    TextEdit { id: input; width: inputFlick.width
                                               height: Math.max(inputFlick.height,
                                                   implicitHeight)
                                               color: Theme.text; font.family: Theme.font
                                               font.pixelSize: 20; wrapMode: TextEdit.Wrap
                                               lineHeight: 1.3
                                               selectByMouse: true
                                               selectionColor: Theme.selection
                                               selectedTextColor: Theme.text
                                               Accessible.role: Accessible.EditableText
                                               Accessible.name: qsTr("Text to translate from %1")
                                                   .arg(win.langName(win.fromLang))
                                               cursorDelegate: Rectangle {
                                                   width: 2; color: Theme.accent
                                                   visible: input.activeFocus }
                                               onTextChanged: win.run()
                                               onCursorPositionChanged: {
                                                   var r = positionToRectangle(cursorPosition)
                                                   if (r.y < inputFlick.contentY)
                                                       inputFlick.contentY = Math.max(0, r.y - 8)
                                                   else if (r.y + r.height > inputFlick.contentY + inputFlick.height)
                                                       inputFlick.contentY = r.y + r.height - inputFlick.height + 8
                                               }
                                               Keys.onEscapePressed: win.clearInput() } }
                                    Text { visible: input.text.length === 0
                                           width: parent.width
                                           wrapMode: Text.Wrap
                                           text: win.fromLang === "en" ? qsTr("Type English words or a phrase…")
                                               : win.fromLang === "hi" ? "हिंदी शब्द लिखें… (romanised works too)"
                                               : "मराठी शब्द लिहा… (romanised works too)"
                                           color: Theme.muted; font.family: Theme.font; font.pixelSize: 20
                                           lineHeight: 1.3 } }
                                // Romanisation of the source itself
                                // (stored forms only), when the
                                // source is Hindi/Marathi.
                                Text { width: parent.width; elide: Text.ElideRight
                                       height: 18
                                       opacity: win.sourceRoman.length > 0
                                                && win.fromLang !== "en" ? 1 : 0
                                       text: win.sourceRoman; color: Theme.accent
                                       font.family: Theme.font; font.pixelSize: 14
                                       font.italic: true }
                                // Language guess is offered, never
                                // applied on its own.
                                Flow { width: parent.width; spacing: 8
                                       visible: win.detectedLang.length > 0
                                                && win.detectedLang !== win.fromLang
                                                && input.text.trim().length > 0
                                    Chip { label: qsTr("Looks like %1 — use as source")
                                               .arg(win.langName(win.detectedLang))
                                           onTapped: win.setFrom(win.detectedLang) } }
                                // Wraps at narrow widths instead of
                                // squeezing the buttons off the pane.
                                Flow { width: parent.width; spacing: 8
                                    Text { id: charCount
                                           text: qsTr("%1 characters · %2 words")
                                               .arg(input.text.length)
                                               .arg(input.text.trim().length === 0 ? 0
                                                    : input.text.trim().split(/\s+/).length)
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
                                    border.color: Theme.accent } } }
                        GlassPanel { width: (parent.width - 12) / 2
                                     height: paneRow.height
                                     radius: Theme.radiusCard
                                     color: Theme.reduceTransparency
                                            ? Theme.glass : Theme.grouped
                                     border.width: 1; border.color: Theme.separator
                            Column { id: targetCol; anchors.fill: parent
                                     anchors.margins: 16; spacing: 8
                                Row { width: parent.width; spacing: 8
                                    Text { id: toTitle
                                           text: win.langName(win.toLang)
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
                                            icon: Translator.speaking
                                                  && Translator.speakingSide === "target"
                                                  ? "stop" : "sound"
                                            label: Translator.speaking
                                                   && Translator.speakingSide === "target"
                                                   ? qsTr("Stop speaking")
                                                   : qsTr("Listen")
                                            selected: Translator.speaking
                                                      && Translator.speakingSide === "target"
                                            enabled: win.result.length > 0
                                                     || (Translator.speaking
                                                         && Translator.speakingSide === "target")
                                            onClicked: win.listenTarget() }
                                        GlassIconButton { icon: "star"
                                            label: win.isFav(input.text.trim())
                                                   ? qsTr("Remove favourite")
                                                   : qsTr("Favourite")
                                            selected: win.isFav(input.text.trim())
                                            enabled: input.text.trim().length > 0 && win.known > 0
                                            onClicked: win.toggleFav() }
                                        GlassIconButton {
                                            icon: win.copied ? "check" : "copy"
                                            label: win.copied ? qsTr("Copied") : qsTr("Copy")
                                            enabled: win.result.length > 0
                                            onClicked: win.copyResult() }
                                        GlassIconButton { icon: "share"
                                            label: qsTr("Copy both")
                                            enabled: win.result.length > 0
                                            onClicked: win.copyBoth() } } } }
                                Item { id: resultPane
                                       width: parent.width; height: 124
                                    NumberAnimation { id: resultFade
                                        target: resultPane
                                        property: "opacity"; to: 1
                                        duration: Theme.fadeMs
                                        easing.type: Easing.OutCubic }
                                    Flickable { anchors.fill: parent; clip: true
                                        boundsBehavior: Flickable.StopAtBounds
                                        contentHeight: Math.max(height,
                                            resultEdit.implicitHeight)
                                    TextEdit { id: resultEdit
                                               width: parent.width
                                               height: Math.max(parent.height,
                                                   implicitHeight)
                                               readOnly: true
                                               Accessible.role: Accessible.StaticText
                                               Accessible.name: win.result
                                               Accessible.description: win.roman
                                               selectByMouse: true; textFormat: TextEdit.RichText
                                               text: win.resultRich
                                               lineHeight: 1.3
                                               selectionColor: Theme.selection
                                               selectedTextColor: Theme.text
                                               Accessible.role: Accessible.StaticText
                                               Accessible.name: win.result.length > 0
                                                   ? win.result
                                                   : qsTr("Translation appears here")
                                               color: Theme.text; font.family: Theme.font
                                               font.pixelSize: 20; wrapMode: TextEdit.Wrap } }
                                    Text { visible: win.result.length === 0
                                           width: parent.width
                                           wrapMode: Text.Wrap
                                           text: qsTr("Translation appears here")
                                           color: Theme.muted; font.family: Theme.font; font.pixelSize: 20
                                           lineHeight: 1.3 } }
                                Text { width: parent.width; elide: Text.ElideRight
                                       height: 18
                                       opacity: win.roman.length > 0
                                                && win.toLang !== "en" ? 1 : 0
                                       text: win.roman; color: Theme.accentText
                                       font.family: Theme.font; font.pixelSize: 14
                                       font.italic: true }
                                Flow { width: parent.width; spacing: 8
                                    Rectangle { width: Math.min(
                                                    covText.implicitWidth + 20,
                                                    parent.width)
                                                height: 24; radius: 12
                                                visible: win.total > 0
                                                color: win.known === win.total
                                                       ? Theme.selection
                                                       : Theme.capsule
                                                Behavior on color { ColorAnimation {
                                                    duration: Theme.fadeMs } }
                                                Behavior on width { NumberAnimation {
                                                    duration: Theme.springMs
                                                    easing.type: Easing.OutCubic } }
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
                             visible: win.wordBreakdown.length > 0
                        SectionLabel { text: qsTr("Word by word") }
                        Flow { width: parent.width; spacing: 8
                            Repeater { model: win.wordBreakdown
                                Chip { required property var modelData
                                       label: modelData.source
                                       sub: modelData.known
                                            ? modelData.target
                                              + (modelData.derived
                                                 ? qsTr(" · via %1").arg(modelData.root || "")
                                                 : "")
                                              + (modelData.roman && win.toLang !== "en"
                                                 ? " · " + modelData.roman : "")
                                            : qsTr("unknown")
                                       Accessible.description: modelData.known
                                           ? qsTr("%1: %2. Press to copy.")
                                                 .arg(modelData.source)
                                                 .arg(modelData.target)
                                           : qsTr("%1 is not in the dictionary.")
                                                 .arg(modelData.source)
                                       onTapped: {
                                           if (modelData.known)
                                               Translator.copyText(
                                                   modelData.target) } } } } }
                    // suggestions
                    Flow { width: parent.width; spacing: 8
                          visible: height > 1; clip: true
                          height: win.suggestions.length > 0
                                  ? implicitHeight : 0
                          opacity: win.suggestions.length > 0 ? 1 : 0
                          Behavior on height { NumberAnimation {
                              duration: Theme.springMs
                              easing.type: Easing.OutCubic } }
                          Behavior on opacity { NumberAnimation {
                              duration: Theme.fadeMs } }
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
                          visible: height > 1; clip: true
                          height: win.unknownFixes.length > 0
                                  ? implicitHeight : 0
                          opacity: win.unknownFixes.length > 0 ? 1 : 0
                          Behavior on height { NumberAnimation {
                              duration: Theme.springMs
                              easing.type: Easing.OutCubic } }
                          Behavior on opacity { NumberAnimation {
                              duration: Theme.fadeMs } }
                        Text { text: qsTr("Unknown — did you mean")
                               color: Theme.muted
                               font.family: Theme.font; font.pixelSize: Theme.callout
                               height: 30
                               verticalAlignment: Text.AlignVCenter }
                        Repeater { model: win.unknownFixes
                            Chip { required property var modelData
                                   label: win.stripCore(modelData.source)
                                          + " → " + modelData.word
                                   sub: modelData.gloss
                                   onTapped: win.applyFix(modelData.source,
                                                          modelData.word) } } }
                    // phrasebook, grouped by situation; every
                    // phrase is a real dictionary entry
                    Column { width: parent.width; spacing: 8
                        SectionLabel { text: qsTr("Phrasebook") }
                        Repeater { model: Translator.phrasebookCategories()
                            Column { required property var modelData
                                     width: parent.width; spacing: 6
                                Text { text: modelData.category
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.subhead
                                       font.weight: Font.DemiBold }
                                Flow { width: parent.width; spacing: 8
                                    Repeater { model: modelData.phrases
                                        Chip { required property string modelData
                                               label: modelData
                                               onTapped: { win.fromLang = "en"
                                                           if (win.toLang === "en") win.toLang = "hi"
                                                           win.persistPair()
                                                           input.text = modelData; win.run()
                                                           input.forceActiveFocus() } } } } } }
                    // Dictionary browser: search every stored entry
                    // by English, Hindi, Marathi or romanisation;
                    // tapping a result loads it into the source
                    // pane (English source, current target kept).
                    Column { width: parent.width; spacing: 8
                        SectionLabel { text: qsTr("Dictionary") }
                        GlassTextField { id: dictField; width: parent.width
                            placeholder: qsTr("Search %1 entries — English, हिंदी, मराठी or romanised…")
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
                            Repeater { model: win.dictResults
                                Chip { required property var modelData
                                       label: modelData.en
                                       sub: modelData.hi
                                            + (modelData.roman.length
                                               ? " · " + modelData.roman : "")
                                            + (modelData.mr !== modelData.hi
                                               ? " · " + modelData.mr : "")
                                       Accessible.description: qsTr("%1: Hindi %2, Marathi %3. Press to translate.")
                                           .arg(modelData.en).arg(modelData.hi)
                                           .arg(modelData.mr)
                                       onTapped: {
                                           win.fromLang = "en"
                                           if (win.toLang === "en") win.toLang = "hi"
                                           win.persistPair()
                                           input.text = modelData.en
                                           win.run(); input.forceActiveFocus()
                                       } } } } }
                    Row { width: parent.width; spacing: 6
                          visible: Translator.error.length > 0
                        GlassIcon { name: "warning"; width: 15; height: 15
                                    color: Theme.danger
                                    anchors.verticalCenter: parent.verticalCenter }
                        Text { width: parent.width - 57; wrapMode: Text.Wrap
                               color: Theme.danger; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: Translator.error }
                        GlassIconButton { icon: "x"
                            label: qsTr("Dismiss error")
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: Translator.clearError() } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           text: qsTr("Phrases match whole, contractions expand (don't → do not), and derived forms match via their root word, underlined (books → book). Unknown words are marked, never guessed; a mistyped word offers did-you-mean fixes from the dictionary, applied only when you tap one. Hindi and Marathi can also be typed in romanised form (namaste, dhanyavaad).")
                                 + " " + (Translator.speechAvailable
                                     ? qsTr("Listen speaks with the system voice; Hindi and Marathi need a matching voice installed in the speech tool.")
                                     : qsTr("Listen needs a system speech tool (speech-dispatcher or espeak), which is not installed."))
                                 + " " + (Translator.ocrAvailable
                                     ? qsTr("From image reads text from a still image with tesseract in the source language; Hindi and Marathi need their language data installed.")
                                     : qsTr("Reading text from an image needs tesseract, which is not installed."))
                                 + " " + qsTr("The language pair is remembered, a likely source language is offered (never switched for you), and numbers show their spoken form where the dictionary knows it.")
                                 + " " + (Translator.dictationAvailable
                                     ? qsTr("Dictate records the microphone and transcribes on this device with whisper; Hindi and Marathi need a multilingual model, and recording stops by itself after a minute.")
                                     : qsTr("Dictation needs pw-record, whisper-cli and a ggml speech model, which are not all installed.")) }
                }
            }
        }
        // ================= floating sidebar =================
        Item { width: 296; height: parent.height
            // Floating sidebar inset on every side like the
            // other apps (was flush to the left window edge,
            // shadow clipped, corners squared by the frame).
            Rectangle { anchors.fill: parent; anchors.margins: 6
                        anchors.topMargin: 12; anchors.bottomMargin: 2
                        radius: Theme.radiusCard + 2
                        color: Theme.shadowSoft
                        opacity: Theme.reduceTransparency ? 0 : 0.55 }
            GlassSidebar { anchors.fill: parent; anchors.margins: 8
                Column { anchors.fill: parent; anchors.margins: 12; spacing: 8
                    Row { id: sideHead; width: parent.width; spacing: 8
                        GlassSegmented { id: sideSeg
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
                    Text { width: parent.width; leftPadding: 4
                           elide: Text.ElideRight
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           text: win.sideTab === "history"
                               ? qsTr("%1 translation(s) kept on this device")
                                     .arg(Translator.history.length)
                               : qsTr("%1 favourite(s) kept on this device")
                                     .arg(Translator.favourites.length) }
                    GlassTextField { id: sideFilterField; width: parent.width
                        placeholder: win.sideTab === "history"
                                     ? qsTr("Search history…")
                                     : qsTr("Search favourites…")
                        Accessible.name: placeholder
                        onTextChanged: win.sideFilter = text
                        Keys.onEscapePressed: text = "" }
                    Item { width: parent.width; height: parent.height - 118
                        EmptyState { anchors.centerIn: parent; width: parent.width
                            visible: sideList.count === 0
                            icon: win.sideFilter.trim().length > 0 ? "search"
                                  : win.sideTab === "history" ? "clock" : "star"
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
                            duration: Theme.fadeMs
                            easing.type: Easing.OutCubic }
                        ListView { id: sideList; anchors.fill: parent; clip: true
                                   spacing: 2
                                   boundsBehavior: Flickable.StopAtBounds
                                   add: Transition { NumberAnimation {
                                       property: "opacity"; from: 0; to: 1
                                       duration: Theme.fadeMs } }
                                   remove: Transition { NumberAnimation {
                                       property: "opacity"; to: 0
                                       duration: Theme.fadeMs } }
                                   displaced: Transition { NumberAnimation {
                                       property: "y"; duration: Theme.springMs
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
                                border.width: sideRow.activeFocus ? 2 : 0
                                border.color: Theme.accent
                                activeFocusOnTab: true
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
                                    duration: Theme.fadeMs } }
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
                                    Text { text: win.langName(sideRow.modelData.from) + " · "
                                               + win.langName(sideRow.modelData.to)
                                               + (sideRow.modelData.at > 0
                                                  ? " · " + Qt.formatDateTime(
                                                        new Date(sideRow.modelData.at),
                                                        "d MMM, h:mm")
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
                                        duration: Theme.fadeMs } }
                                    onClicked: win.sideTab === "history"
                                        ? Translator.removeHistory(sideRow.modelData.origIndex)
                                        : Translator.removeFavourite(sideRow.modelData.origIndex) }
                                MouseArea { id: sideArea; anchors.fill: parent
                                            hoverEnabled: true; z: -1
                                            onClicked: win.restore(sideRow.modelData) } } } } }
            } }
    }
    GlassDialog { id: clearDialog; destructive: true; glyph: "!"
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
    Connections { target: Translator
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
                      win.run(); input.forceActiveFocus()
                  } }
    Shortcut { sequence: "Ctrl+Shift+S"; onActivated: win.swap() }
    Shortcut { sequence: "Ctrl+L"; onActivated: input.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+O"; onActivated: imageDialog.open() }
    Shortcut { sequence: "Ctrl+Shift+D"; onActivated: win.dictate() }
    Shortcut { sequence: "Ctrl+Shift+C"; onActivated: win.copyResult() }
    Shortcut { sequence: "Ctrl+Shift+F"; onActivated: win.toggleFav() }
    Shortcut { sequence: "Ctrl+Shift+L"; onActivated: win.listenTarget() }
    Shortcut { sequence: "Ctrl+Shift+Backspace"
               onActivated: win.clearInput() }
}
