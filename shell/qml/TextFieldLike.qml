import QtQuick
import GlassShell
import GlassUI as GlassUI
// Glass search capsule: magnifier glyph + field, prototype grammar.
Rectangle {
    id: root
    property alias text: input.text
    property string placeholder: "Search"
    // Accessible name when the placeholder is an instruction
    // rather than a name ("Type, then Enter"); empty keeps the
    // placeholder as the name (Search/Launcher grammar).
    property string accessibleName: ""
    property bool showIcon: true
    signal accepted()
    signal navigate(int dir)
    // PageUp/PageDown jump a page of results (list surfaces);
    // grid surfaces simply don't connect it.
    signal pageNavigate(int dir)
    // Grid surfaces (Launcher): all four arrows move the selection.
    // Left/Right then no longer move the text cursor (Home/End still
    // do) -- Launchpad grammar, and only when gridArrows is set, so
    // list surfaces (Search) keep cursor editing.
    signal arrowPressed(int dx, int dy)
    signal escapePressed()
    // Settings > Trackpad > Look up & data detectors: the word
    // under the gesture, for the host panel to look up.
    signal lookUp(string word)
    // Settings > Keyboard > Keyboard navigation: Tab/Shift-Tab
    // move through results instead of leaving the field.
    signal tabNavigate(int dir)
    property bool gridArrows: false
    readonly property bool fieldFocused: input.activeFocus
    height: 44; radius: 22; color: Theme.card
    border.color: input.activeFocus ? Theme.focusRing : Theme.hairline
    border.width: input.activeFocus
        ? (Theme.keyboardNavigation ? 3 : 2) : 1
    Behavior on border.color { ColorAnimation { duration: Theme.fadeMs } }
    Behavior on border.width { NumberAnimation {
        duration: Theme.reduceMotion ? 0 : Theme.fadeMs
        easing.type: Easing.OutQuint } }
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    function forceActiveFocus() { input.forceActiveFocus() }
    function clear() { input.text = "" }
    GlassEdge { anchors.fill: parent; radius: root.radius }
    GlassUI.GlassIcon { id: glyph; visible: root.showIcon; name: "search"
        width: 17; height: 17; color: Theme.muted
        anchors.left: parent.left; anchors.leftMargin: 15
        anchors.verticalCenter: parent.verticalCenter }
    // Settings > Keyboard text options (customize/keyboard-*,
    // read live) + Text Replacements (customize/text-replacements
    // JSON): enforced in Vision shell text fields (Search,
    // Launcher) as you type. Transforms only touch the text just
    // before the cursor, never rewrite earlier words.
    property bool applyingTransform: false
    // Settings > Accessibility > Speak typing feedback: the word
    // just completed (space/punctuation typed after it) is spoken
    // by the shell; System gates on the shared a11y pref, so this
    // call is inert while the row is off. Deletions and
    // programmatic clears never speak (text must have grown).
    property string prevText: ""
    function noteTypingFeedback() {
        var text = input.text
        var grew = text.length > root.prevText.length
        root.prevText = text
        if (!grew || text.length < 2) return
        var last = text.charAt(text.length - 1)
        if (" .,!?;:".indexOf(last) < 0) return
        var word = text.substring(0, text.length - 1)
            .split(/\s+/).pop()
        if (word) System.speakTypingFeedback(word)
    }
    function prefOn(key, fallback) {
        var v = ShellPrefs.sharedGet("customize/" + key, "")
        if (v === "" || v === undefined || v === null) return fallback
        return v === true || v === "true" || v === 1 || v === "1"
    }
    function replacements() {
        try {
            var arr = JSON.parse(String(ShellPrefs.sharedGet(
                "customize/text-replacements", "[]")))
            return Array.isArray(arr) ? arr : []
        } catch (e) { return [] }
    }
    function applyTextOptions() {
        if (root.applyingTransform) return
        var text = input.text, cur = input.cursorPosition
        if (cur <= 0) return
        var before = text.substring(0, cur)
        var after = text.substring(cur)
        var out = before
        // Text replacement: "<shortcut><space>" expands.
        if (before.endsWith(" ")) {
            var word = before.substring(0, before.length - 1)
                .split(/\s+/).pop()
            var reps = root.replacements()
            for (var i = 0; i < reps.length; ++i) {
                // Case-insensitive: Capitalise may already have
                // upper-cased the shortcut's first letter.
                if (reps[i].from
                        && reps[i].from.toLowerCase()
                           === word.toLowerCase() && reps[i].to) {
                    out = before.substring(
                        0, before.length - 1 - word.length)
                        + reps[i].to + " "
                    break
                }
            }
        }
        // Correct spelling automatically (Settings > Keyboard):
        // a small common-typo list, applied to the word just
        // finished (space/punctuation typed after it), first
        // letter case preserved. Shell fields only -- this is
        // not a system-wide spellchecker and the row says so.
        if (out === before
                && root.prefOn(
                       "keyboard-correct-spelling-automatically",
                       true)
                && /[A-Za-z][ .,!?;:]/.test(before.slice(-2))) {
            var typos = { "teh": "the", "adn": "and",
                "taht": "that", "wiht": "with", "thier": "their",
                "recieve": "receive", "seperate": "separate",
                "occured": "occurred", "accomodate": "accommodate",
                "definately": "definitely", "enviroment": "environment",
                "goverment": "government", "independant": "independent",
                "neccessary": "necessary", "noticable": "noticeable",
                "occassion": "occasion", "posession": "possession",
                "preferance": "preference", "publically": "publicly",
                "refering": "referring", "remeber": "remember",
                "rythm": "rhythm", "succesful": "successful",
                "tendancy": "tendency", "tommorrow": "tomorrow",
                "truely": "truly", "untill": "until",
                "wierd": "weird", "writen": "written",
                "langage": "language", "libary": "library",
                "maintainance": "maintenance", "millenium": "millennium",
                "questionaire": "questionnaire", "realy": "really",
                "similiar": "similar", "speach": "speech",
                "threshhold": "threshold", "vaccuum": "vacuum",
                "vegeterian": "vegetarian", "withing": "within" }
            var tail = before.charAt(before.length - 1)
            var word = before.substring(0, before.length - 1)
                .split(/[^A-Za-z]+/).pop()
            var fixed = word ? typos[word.toLowerCase()] : undefined
            if (fixed && fixed !== word.toLowerCase()) {
                if (word.charAt(0) === word.charAt(0).toUpperCase())
                    fixed = fixed.charAt(0).toUpperCase()
                        + fixed.substring(1)
                out = before.substring(
                        0, before.length - 1 - word.length)
                    + fixed + tail
            }
        }
        if (out === before
                && root.prefOn("keyboard-add-full-stop-with-double-space",
                               true)
                && /[A-Za-z0-9]  $/.test(before))
            out = before.substring(0, before.length - 2) + ". "
        if (out === before
                && root.prefOn("keyboard-use-smart-quotes-and-dashes",
                               true)) {
            if (before.endsWith("--"))
                out = before.substring(0, before.length - 2) + "\u2014"
            else if (before.endsWith("..."))
                out = before.substring(0, before.length - 3) + "\u2026"
            else if (before.endsWith("\u0022")) {
                var prev = before.charAt(before.length - 2)
                out = before.substring(0, before.length - 1)
                    + (prev === "" || prev === " " || prev === "(" 
                       ? "\u201c" : "\u201d")
            } else if (before.endsWith("\u0027")) {
                var prev2 = before.charAt(before.length - 2)
                out = before.substring(0, before.length - 1)
                    + (prev2 === "" || prev2 === " " || prev2 === "(" 
                       ? "\u2018" : "\u2019")
            }
        }
        if (out === before
                && root.prefOn("keyboard-capitalise-words-automatically",
                               true)
                && /(^|[.!?] )[a-z]$/.test(before))
            out = before.substring(0, before.length - 1)
                + before.charAt(before.length - 1).toUpperCase()
        if (out === before) return
        root.applyingTransform = true
        input.text = out + after
        input.cursorPosition = out.length
        root.applyingTransform = false
    }
    // Settings > AutoFill & Passwords > AutoFill contact
    // information: while on, a shell field ghost-completes a
    // contact e-mail address (glass-contacts data via
    // System.contactResults) when the word being typed is its
    // prefix; Tab or Right-at-end accepts. Off = no lookup.
    property string ghost: ""
    function updateGhost() {
        root.ghost = ""
        if (!root.prefOn("autofill-contact", false)) return
        if (input.cursorPosition !== input.text.length) return
        var word = input.text.split(/\s+/).pop()
        if (!word || word.length < 2) return
        var hits = System.contactResults(word, 5)
        for (var i = 0; i < hits.length; ++i) {
            var email = hits[i].email || ""
            if (email.length > word.length
                    && email.toLowerCase().indexOf(
                           word.toLowerCase()) === 0) {
                root.ghost = email.substring(word.length)
                return
            }
        }
    }
    function acceptGhost() {
        if (root.ghost.length === 0) return false
        input.text = input.text + root.ghost
        input.cursorPosition = input.text.length
        root.ghost = ""
        return true
    }
    TextInput { id: input; clip: true; color: Theme.text
        selectionColor: Theme.selection
        selectedTextColor: Theme.text
        Accessible.role: Accessible.EditableText
        Accessible.name: root.accessibleName !== ""
            ? root.accessibleName : root.placeholder
        Accessible.description: root.ghost.length > 0
            ? qsTr("Suggestion: %1. Press Tab to accept.")
                  .arg(input.text + root.ghost) : ""
        onTextChanged: { root.applyTextOptions()
                         root.noteTypingFeedback()
                         root.updateGhost() }
        onCursorPositionChanged: root.updateGhost()
        anchors.left: root.showIcon ? glyph.right : parent.left
        anchors.leftMargin: root.showIcon ? 9 : 16
        anchors.right: parent.right; anchors.rightMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        font.family: Theme.font; font.pixelSize: 16
        onAccepted: root.accepted()
        Keys.onUpPressed: event => {
            root.navigate(-1); root.arrowPressed(0, -1)
            event.accepted = true }
        Keys.onDownPressed: event => {
            root.navigate(1); root.arrowPressed(0, 1)
            event.accepted = true }
        Keys.onLeftPressed: event => {
            if (root.gridArrows) {
                root.arrowPressed(-1, 0); event.accepted = true } }
        Keys.onRightPressed: event => {
            if (input.cursorPosition === input.text.length
                    && root.acceptGhost())
                event.accepted = true
            else if (root.gridArrows) {
                root.arrowPressed(1, 0); event.accepted = true } }
        // Return/Enter: TextInput.accepted above covers both keys.
        Keys.onPressed: event => {
            // Ctrl+N/P: mac text-field next/previous (Spotlight
            // grammar), same path as Down/Up.
            if (event.modifiers & Qt.ControlModifier) {
                if (event.key === Qt.Key_N) {
                    root.navigate(1); root.arrowPressed(0, 1)
                    event.accepted = true
                } else if (event.key === Qt.Key_P) {
                    root.navigate(-1); root.arrowPressed(0, -1)
                    event.accepted = true
                }
            } else if (event.key === Qt.Key_PageDown) {
                root.pageNavigate(1); event.accepted = true
            } else if (event.key === Qt.Key_PageUp) {
                root.pageNavigate(-1); event.accepted = true
            }
        }
        Keys.onEscapePressed: event => {
            root.escapePressed(); event.accepted = true }
        Keys.onTabPressed: event => {
            if (root.acceptGhost()) event.accepted = true
            else if (Theme.keyboardNavigation) {
                root.tabNavigate(1); event.accepted = true } }
        Keys.onBacktabPressed: event => {
            if (Theme.keyboardNavigation) {
                root.tabNavigate(-1); event.accepted = true } } }
    Text { x: input.x + input.contentWidth + 1
        anchors.verticalCenter: parent.verticalCenter
        text: root.ghost; color: Theme.muted; opacity: Theme.ghostOpacity
        font.family: Theme.font; font.pixelSize: 16
        visible: root.ghost.length > 0 }
    Text { anchors.left: input.left; anchors.right: parent.right
        anchors.rightMargin: 16; elide: Text.ElideRight
        anchors.verticalCenter: parent.verticalCenter
        text: root.placeholder; color: Theme.muted
        font.family: Theme.font; font.pixelSize: 16
        visible: input.text === "" }
    // Behind the input: clicks on the glyph/padding focus the field,
    // clicks in the text place the cursor / select as usual.
    MouseArea { anchors.fill: parent; z: -1
                onClicked: input.forceActiveFocus() }
    // Look up & data detectors (shared customize/*, read at
    // gesture time so the picker applies live): three-finger tap
    // reaches the shell as a middle click; force click has no
    // pressure channel to Qt here, so that choice maps to
    // press-and-hold on the word (the Settings row says so).
    // Off disables both. The word is the selection, or the word
    // under the pointer.
    function lookUpMode() {
        return String(ShellPrefs.sharedGet(
            "customize/trackpad-look-up-data-detectors",
            "Force click with one finger")) }
    function wordAt(point) {
        if (input.selectedText.length > 0)
            return input.selectedText.trim()
        var pos = input.positionAt(point.x - input.x, point.y - input.y)
        var text = input.text
        var start = pos, end = pos
        while (start > 0 && /[A-Za-z0-9'-]/.test(text.charAt(start - 1)))
            start--
        while (end < text.length && /[A-Za-z0-9'-]/.test(text.charAt(end)))
            end++
        return text.substring(start, end) }
    TapHandler {
        acceptedButtons: Qt.MiddleButton
        onTapped: (eventPoint) => {
            if (root.lookUpMode() !== "Tap with three fingers") return
            var w = root.wordAt(eventPoint.position)
            if (w.length >= 2) root.lookUp(w) } }
    TapHandler {
        acceptedButtons: Qt.LeftButton
        longPressThreshold: 0.6
        onLongPressed: {
            if (root.lookUpMode() !== "Force click with one finger")
                return
            var w = root.wordAt(point.position)
            if (w.length >= 2) root.lookUp(w) } }
}
