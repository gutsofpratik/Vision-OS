pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassTranslate
// Translate — Tahoe grammar: transparent unified toolbar, segmented
// language pickers around a swap disc, source/target panes as grouped
// inset cards with icon-capsule actions, floating glass history /
// favourites sidebar. Offline English / Hindi / Marathi dictionary
// (word and phrase lookup, honestly labelled: not sentence machine
// translation). No network is used, ever. Original design.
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
            { label: qsTr("Clear History…"), action: "app:clear-history" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("View"), items: [
            { label: qsTr("Swap Languages"), action: "app:swap" } ] },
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
        else if (actionId === "swap") win.swap()
    }
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        if (Translator.screenshotDemo())
            input.text = "Good morning friend, thank you very much"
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
    property var suggestions: []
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
        win.known = r.known; win.total = r.total
        var parts = []
        for (var i = 0; i < r.words.length; ++i) {
            var w = r.words[i]
            parts.push(w.known ? win.esc(w.target)
                : "<font color=\"#e5484d\"><u>" + win.esc(w.target) + "</u></font>")
        }
        win.resultRich = parts.join(" ")
        var words = input.text.trim().split(/\s+/)
        var last = words.length ? words[words.length - 1] : ""
        var sug = last.length >= 2 && !input.text.endsWith(" ")
            ? Translator.suggest(last, win.fromLang) : []
        win.suggestions = sug.filter(function(x) {
            return x.word.toLowerCase() !== last.toLowerCase() })
        if (input.text.trim().length > 0 && win.known > 0) historyTimer.restart()
    }
    function setFrom(code) {
        if (code === win.toLang) win.toLang = win.fromLang
        win.fromLang = code; win.run()
        if (!Theme.reduceMotion) resultFade.restart()
    }
    function setTo(code) {
        if (code === win.fromLang) win.fromLang = win.toLang
        win.toLang = code; win.run()
        if (!Theme.reduceMotion) resultFade.restart()
    }
    function swap() {
        win.swapRot += 180
        var t = win.fromLang; win.fromLang = win.toLang; win.toLang = t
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
    function restore(entry) {
        win.fromLang = entry.from; win.toLang = entry.to
        input.text = entry.source; win.run(); input.forceActiveFocus()
    }
    Timer { id: historyTimer; interval: 1400
            onTriggered: Translator.recordHistory(input.text.trim(), win.result,
                                                 win.fromLang, win.toLang) }
    Timer { id: copiedTimer; interval: 1600; onTriggered: win.copied = false }

    component Chip: Rectangle {
        id: chip
        property string label: ""; property string sub: ""
        signal tapped()
        width: chipText.implicitWidth + 22; height: 30; radius: 15
        color: chipArea.containsMouse ? Theme.selection : Theme.grouped
        scale: chipArea.pressed ? 0.95 : 1
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Behavior on scale { NumberAnimation { duration: Theme.fadeMs
                                              easing.type: Easing.OutCubic } }
        Text { id: chipText; anchors.centerIn: parent
               text: chip.sub.length ? chip.label + "  ·  " + chip.sub : chip.label
               color: Theme.text; font.family: Theme.font
               font.pixelSize: Theme.callout }
        MouseArea { id: chipArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: chip.tapped() }
    }
    component SectionLabel: Text {
        color: Theme.muted; font.family: Theme.font
        font.pixelSize: Theme.subhead; font.weight: Font.DemiBold
    }

    // Pure content ground (white light / near-black dark); glass is
    // chrome only — floating sidebar + toolbar capsules float over it.
    Rectangle { anchors.fill: parent; radius: Theme.windowRadius
                color: Theme.content; z: -2 }

    // ================= unified toolbar =================
    GlassToolbar {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 2
