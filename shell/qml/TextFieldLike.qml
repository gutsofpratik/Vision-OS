import QtQuick
import QtQuick.Window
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
    // Leading glyph: Search swaps magnifier -> mode glyph
    // (Applications/Files/Actions/Clipboard, video f-0207).
    property string glyphName: "search"
    property int fontSize: 16 // Search capsule sets the large video scale
    signal accepted()
    signal navigate(int dir)
    // PageUp/PageDown jump a page of results (list surfaces);
    // grid surfaces simply don't connect it.
    signal pageNavigate(int dir)
    // batch897: opt-in Home/End selection jump (Search expanded);
    // default off keeps text-cursor Home/End everywhere else.
    signal homeEndNavigate(int dir)
    property bool homeEndEnabled: false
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
    // batch872: host has its own tab stops (Launcher chips/
    // token/sort) -- Tab/Backtab leave the field to them
    // instead of tabNavigate grid moves (arrows do the grid).
    property bool tabToControls: false
    // Cmd/Ctrl+1..9 quick keys (Search result pills).
    signal quickKey(int index)
    property bool gridArrows: false
    // batch677 F2: prose transforms (autocorrect/smart quotes/
    // capitalise/replacements) are opt-in for prose hosts only
    // (Accessibility Type-to-speak). Search/Launcher/Control
    // queries stay literal, macOS Spotlight grammar.
    property bool proseTransforms: false
    // batch677 F8: host opt-ins so unconnected keys fall
    // through instead of dying in hosts with no handler.
    property bool navigateKeys: false
    property bool pageKeys: false
    property bool quickKeys: false
    readonly property bool rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    // batch677 F11: below this the glyph stands down so the
    // input keeps a usable width instead of going negative.
    readonly property bool squeezed: root.width > 0
        && root.width < 140
    LayoutMirroring.enabled: root.rtl
    LayoutMirroring.childrenInherit: true
    // Host material: Search capsule darkens charcoal in Dark
    // (Theme.searchGlass, round 2); fields inside a plate
    // (Launcher) keep the card step over their plate.
    property color fill: Theme.card
    // Bare: plain header grammar inside an expanded panel
    // (video 03:39 Search / 03:27 Launcher): glyph + text,
    // no capsule chrome; the panel behind is the glass.
    property bool bare: false
    // Bare field on a weak panel veil (Launcher header):
    // placeholder takes the panel halo recipe (batch66);
    // capsule/in-plate fields keep plain muted placeholder.
    property bool placeholderHalo: false
    // In-scene glass backdrop for floating capsules (Search):
    // blurred+refracted wallpaper under the fill veil, same
    // GlassBackdrop recipe as every shell surface; stands
    // down on the KWin heartbeat for that surface.
    property string backdropSurface: ""
    property string backdropAnchor: ""
    // Capsule-class refraction (Search): panel bezel 18 /
    // shift 16 on a 48px capsule warped the whole field
    // (f-0050 bend lives in the outer ~10px, centre clear).
    property real backdropBezel: Theme.panelBezel
    property real backdropRimShift: Theme.panelRimShift
    property real backdropRimExponent: Theme.panelRimExponent
    readonly property bool fieldFocused: input.activeFocus
    implicitHeight: Math.max(44, root.fontSize + 28)
    height: implicitHeight; radius: height / 2
    // Veil counted ONCE (Dec 23): body fill + veil rect over
    // the backdrop double-counted it -- with the VM backdrop
    // stood down that was ~0.94 opaque charcoal at Tinted
    // (Pratik photo: dark opaque Spotlight). Backdrop
    // surfaces keep only the veil rect over the backdrop.
    // batch677 F1: under Reduce Transparency the backdrop and
    // veil stand down, so the root itself paints the (solid
    // under _solid) fill -- never a fill-less capsule. IC alone
    // keeps the veil, which paints the solid searchVeil.
    color: root.bare
           || (root.backdropSurface !== ""
               && !Theme.reduceTransparency)
           ? "transparent" : root.fill
    border.color: root.bare ? "transparent"
                  : input.activeFocus ? Theme.focusRing : Theme.hairline
    border.width: input.activeFocus
        ? (Theme.keyboardNavigation ? 3 : 2) : 1
    Behavior on border.color { ColorAnimation {
        duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
    Behavior on border.width { NumberAnimation {
        duration: Theme.reduceMotion ? 0 : Theme.fadeMs
        easing.type: Easing.OutQuint } }
    Behavior on color { ColorAnimation {
        duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
    // No piece shadow (Pratik Dec 24): floating glass
    // sits shadowless on wallpaper (f-0053/f-0057).
    GlassBackdrop { anchors.fill: parent
        visible: !root.bare && root.backdropSurface !== ""
                 && !Theme.reduceTransparency
        surface: root.backdropSurface
        anchorKind: root.backdropAnchor
        bezel: root.backdropBezel
        rimShift: root.backdropRimShift
        rimExponent: root.backdropRimExponent
        radius: root.radius }
    Rectangle { anchors.fill: parent; radius: root.radius
        visible: !root.bare && root.backdropSurface !== ""
                 && !Theme.reduceTransparency
        color: root.fill }
    function forceActiveFocus() { input.forceActiveFocus() }
    function clear() { input.text = "" }
    GlassEdge { anchors.fill: parent; radius: root.radius
                visible: !root.bare }
    GlassUI.GlassIcon { id: glyph
        visible: root.showIcon && !root.squeezed
        name: root.glyphName
        width: 19; height: 19
        color: input.activeFocus ? Theme.text : Theme.muted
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
    property int prevSelStart: 0
    property int prevSelEnd: 0
    // batch677 F10: anchored on the cursor and the just-typed
    // delimiter; paste/programmatic growth never speaks, and a
    // transform rewrite cannot re-enter (typed gate upstream).
    function noteTypingFeedback(typedSingle) {
        if (!typedSingle) return
        var text = input.text, cur = input.cursorPosition
        if (cur < 2) return
        var last = text.charAt(cur - 1)
        if (" .,!?;:".indexOf(last) < 0) return
        var end = cur - 1, start = end
        while (start > 0 && !/\s/.test(text.charAt(start - 1)))
            start--
        if (start < end)
            System.speakTypingFeedback(text.substring(start, end))
    }
    function prefOn(key, fallback) {
        var v = ShellPrefs.sharedGet("customize/" + key, "")
        if (v === "" || v === undefined || v === null) return fallback
        return v === true || v === "true" || v === 1 || v === "1"
    }
    // Keyboard prefs are read on the typing hot path; cache the
    // five booleans and refresh only when the shared store
    // actually changes (was up to five sharedGet calls, each
    // building a "customize/..." string, per keystroke).
    property bool prefSpelling: true
    property bool prefFullStop: true
    property bool prefSmart: true
    property bool prefCapitalise: true
    property bool prefAutofill: false
    function refreshPrefs() {
        root.prefSpelling = root.prefOn(
            "keyboard-correct-spelling-automatically", true)
        root.prefFullStop = root.prefOn(
            "keyboard-add-full-stop-with-double-space", true)
        root.prefSmart = root.prefOn(
            "keyboard-use-smart-quotes-and-dashes", true)
        root.prefCapitalise = root.prefOn(
            "keyboard-capitalise-words-automatically", true)
        root.prefAutofill = root.prefOn("autofill-contact", false)
        if (!root.prefAutofill) { root.ghost = ""; root.ghostWord = "" }
    }
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() {
                      root.refreshPrefs() } }
    Component.onCompleted: root.refreshPrefs()
    // Text replacements: parse the JSON only when the stored
    // string changes, not on every space typed.
    property string replacementsRaw: "\u0000"
    property var replacementsCache: []
    function replacements() {
        var raw = String(ShellPrefs.sharedGet(
            "customize/text-replacements", "[]"))
        if (raw === root.replacementsRaw)
            return root.replacementsCache
        root.replacementsRaw = raw
        try {
            var arr = JSON.parse(raw)
            root.replacementsCache = Array.isArray(arr) ? arr : []
        } catch (e) { root.replacementsCache = [] }
        return root.replacementsCache
    }
    // Common-typo table, built once per field instead of a
    // fresh 44-entry object on every finished word.
    readonly property var typos: ({ "teh": "the", "adn": "and",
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
        "vegeterian": "vegetarian", "withing": "within" })
    function applyTextOptions() {
        if (root.applyingTransform) return
        var text = input.text, cur = input.cursorPosition
        if (cur <= 0) return
        // Cheap gate before any substring/regex/pref work: every
        // transform triggers on space, punctuation, a quote/dash,
        // or a lowercase letter at a sentence start. Ordinary
        // letters (the vast majority of keystrokes) exit here.
        var last = text.charAt(cur - 1)
        if (" .,!?;:\u0022\u0027-".indexOf(last) < 0) {
            if (!root.prefCapitalise || last < "a" || last > "z"
                    || (cur > 1 && !(text.charAt(cur - 2) === " "
                        && ".!?".indexOf(text.charAt(cur - 3)) >= 0)))
                return
        }
        var before = text.substring(0, cur)
        var after = text.substring(cur)
        var out = before
        // Text replacement: "<shortcut><space>" expands.
        if (before.endsWith(" ")) {
            var wEnd = before.length - 1, wStart = wEnd
            while (wStart > 0
                   && !/\s/.test(before.charAt(wStart - 1)))
                wStart--
            var word = before.substring(wStart, wEnd)
            var reps = root.replacements()
            for (var i = 0; i < reps.length; ++i) {
                // Case-insensitive: Capitalise may already have
                // upper-cased the shortcut's first letter.
                if (reps[i] && typeof reps[i].from === "string"
                        && typeof reps[i].to === "string"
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
                && root.prefSpelling
                && /[A-Za-z][ .,!?;:]/.test(before.slice(-2))) {
            var tail = before.charAt(before.length - 1)
            var sEnd = before.length - 1, sStart = sEnd
            while (sStart > 0
                   && /[A-Za-z]/.test(before.charAt(sStart - 1)))
                sStart--
            var word = before.substring(sStart, sEnd)
            var fixed = word ? root.typos[word.toLowerCase()]
                             : undefined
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
                && root.prefFullStop
                && /[A-Za-z0-9]  $/.test(before))
            out = before.substring(0, before.length - 2) + ". "
        if (out === before
                && root.prefSmart) {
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
                && root.prefCapitalise
                && /(^|[.!?] )[a-z]$/.test(before))
            out = before.substring(0, before.length - 1)
                + before.charAt(before.length - 1).toUpperCase()
        if (out === before) return
        // batch677 F3: apply as a remove/insert edit over the
        // changed span only -- wholesale text assignment reset
        // undo and collapsed any selection.
        var oldFull = before + after, newFull = out + after
        var pre = 0
        while (pre < oldFull.length && pre < newFull.length
               && oldFull.charAt(pre) === newFull.charAt(pre))
            pre++
        var suf = 0
        while (suf < oldFull.length - pre
               && suf < newFull.length - pre
               && oldFull.charAt(oldFull.length - 1 - suf)
                  === newFull.charAt(newFull.length - 1 - suf))
            suf++
        root.applyingTransform = true
        if (oldFull.length - suf > pre)
            input.remove(pre, oldFull.length - suf)
        var ins = newFull.substring(pre, newFull.length - suf)
        if (ins.length > 0) input.insert(pre, ins)
        input.cursorPosition = out.length
        root.applyingTransform = false
    }
    // Settings > AutoFill & Passwords > AutoFill contact
    // information: while on, a shell field ghost-completes a
    // contact e-mail address (glass-contacts data via
    // System.contactResults) when the word being typed is its
    // prefix; Tab or Right-at-end accepts. Off = no lookup.
    property string ghost: ""
    // Last word looked up: cursor moves that keep the same
    // trailing word (and re-entries) must not re-run the
    // contact search on every cursor tick.
    property string ghostWord: ""
    function updateGhost() {
        if (!root.prefAutofill
                || input.cursorPosition !== input.text.length) {
            root.ghost = ""; root.ghostWord = ""; return
        }
        var text = input.text, start = text.length
        while (start > 0 && !/\s/.test(text.charAt(start - 1)))
            start--
        var word = text.substring(start)
        if (word === root.ghostWord) return
        root.ghostWord = word
        root.ghost = ""
        if (word.length < 2) return
        var lower = word.toLowerCase()
        var hits = System.contactResults(word, 5)
        for (var i = 0; i < hits.length; ++i) {
            var email = hits[i].email || ""
            if (email.length > word.length
                    && email.toLowerCase().indexOf(lower) === 0) {
                root.ghost = email.substring(word.length)
                return
            }
        }
    }
    function acceptGhost() {
        if (root.ghost.length === 0) return false
        input.insert(input.text.length, root.ghost)
        input.cursorPosition = input.text.length
        root.ghost = ""; root.ghostWord = ""
        return true
    }
    TextInput { id: input; clip: true; color: Theme.text
        // Home/End/Page keys: no Keys.on*Pressed handler
        // exists for them in QtQuick; dispatched in
        // Keys.onPressed below (shell-degraded fix).
        selectionColor: Theme.selection
        selectedTextColor: Theme.text
        Accessible.role: Accessible.EditableText
        Accessible.name: root.accessibleName !== ""
            ? root.accessibleName : root.placeholder
        Accessible.description: root.ghost.length > 0
            ? qsTr("Suggestion: %1. Press Tab to accept.")
                  .arg(input.text + root.ghost) : ""
        onTextChanged: {
            if (root.applyingTransform) {
                root.prevText = input.text; return }
            // batch677 F3: a transform/feedback may only follow
            // ONE character typed at the cursor (selection-
            // replace included). Paste, history recall, look-up
            // sets and clear() never match and stay literal.
            var old = root.prevText, cur = input.cursorPosition
            var base = old.substring(0, root.prevSelStart)
                + old.substring(root.prevSelEnd)
            var typedSingle = input.text.length === base.length + 1
                && cur >= 1
                && input.text.substring(0, cur - 1)
                   === base.substring(0, cur - 1)
                && input.text.substring(cur)
                   === base.substring(cur - 1)
            if (root.proseTransforms && typedSingle)
                root.applyTextOptions()
            root.noteTypingFeedback(typedSingle)
            root.prevText = input.text
            root.updateGhost() }
        onSelectionStartChanged: root.prevSelStart = selectionStart
        onSelectionEndChanged: root.prevSelEnd = selectionEnd
        horizontalAlignment: root.rtl ? TextInput.AlignRight
                                      : TextInput.AlignLeft
        // batch677 F12: steady cursor under Reduce Motion.
        cursorDelegate: Rectangle { width: 2; color: Theme.text
            visible: input.activeFocus
                     && (Theme.reduceMotion || input.cursorVisible) }
        onCursorPositionChanged: root.updateGhost()
        anchors.left: glyph.visible ? glyph.right : parent.left
        anchors.leftMargin: glyph.visible ? 9 : 16
        anchors.right: parent.right
        anchors.rightMargin: clearButton.visible ? 40 : 16
        anchors.verticalCenter: parent.verticalCenter
        font.family: Theme.font; font.pixelSize: root.fontSize
        onAccepted: root.accepted()
        // batch677 F8: one emit path per host mode; hosts with
        // neither handler let the key fall through.
        Keys.onUpPressed: event => {
            if (root.navigateKeys) {
                root.navigate(-1); event.accepted = true }
            else if (root.gridArrows) {
                root.arrowPressed(0, -1); event.accepted = true } }
        Keys.onDownPressed: event => {
            if (root.navigateKeys) {
                root.navigate(1); event.accepted = true }
            else if (root.gridArrows) {
                root.arrowPressed(0, 1); event.accepted = true } }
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
            if (event.key === Qt.Key_Home) {
            if (root.homeEndEnabled) {
                root.homeEndNavigate(-1); event.accepted = true }
            }
            else if (event.key === Qt.Key_End) {
            if (root.homeEndEnabled) {
                root.homeEndNavigate(1); event.accepted = true }
            }
            // Ctrl+N/P: mac text-field next/previous (Spotlight
            // grammar), same path as Down/Up.
            if ((event.modifiers & Qt.ControlModifier)
                    || (event.modifiers & Qt.MetaModifier)) {
                if (root.quickKeys
                        && event.key >= Qt.Key_1
                        && event.key <= Qt.Key_9) {
                    root.quickKey(event.key - Qt.Key_1)
                    event.accepted = true
                } else if (event.key === Qt.Key_N
                           && (root.navigateKeys
                               || root.gridArrows)) {
                    if (root.navigateKeys) root.navigate(1)
                    else root.arrowPressed(0, 1)
                    event.accepted = true
                } else if (event.key === Qt.Key_P
                           && (root.navigateKeys
                               || root.gridArrows)) {
                    if (root.navigateKeys) root.navigate(-1)
                    else root.arrowPressed(0, -1)
                    event.accepted = true
                }
            } else if (event.key === Qt.Key_PageDown
                       && root.pageKeys) {
                root.pageNavigate(1); event.accepted = true
            } else if (event.key === Qt.Key_PageUp
                       && root.pageKeys) {
                root.pageNavigate(-1); event.accepted = true
            }
        }
        // batch677 F4: first Esc clears text (macOS search
        // grammar), second Esc reaches the host to close.
        Keys.onEscapePressed: event => {
            if (input.text !== "") root.clear()
            else root.escapePressed()
            event.accepted = true }
        Keys.onTabPressed: event => {
            if (root.acceptGhost()) event.accepted = true
            else if (root.tabToControls) event.accepted = false
            else if (Theme.keyboardNavigation) {
                root.tabNavigate(1); event.accepted = true } }
        Keys.onBacktabPressed: event => {
            if (root.tabToControls) event.accepted = false
            else if (Theme.keyboardNavigation) {
                root.tabNavigate(-1); event.accepted = true } } }
    // batch677 F7: ghost clipped to the input rect, positioned
    // from the (scroll-aware) cursor rectangle, elided at the
    // right margin -- never paints past the capsule.
    Item { id: ghostClip; clip: true
        x: input.x; y: 0; width: input.width; height: root.height
        Text { x: input.cursorRectangle.x + 1
            width: Math.max(0, ghostClip.width - x)
            elide: Text.ElideRight
            anchors.verticalCenter: parent.verticalCenter
            text: root.ghost; color: Theme.muted
            opacity: Theme.ghostOpacity
            font.family: Theme.font; font.pixelSize: root.fontSize
            visible: root.ghost.length > 0 } }
    Text { anchors.left: input.left; anchors.right: parent.right
        anchors.rightMargin: clearButton.visible ? 40 : 16
        elide: Text.ElideRight
        horizontalAlignment: root.rtl ? Text.AlignRight
                                      : Text.AlignLeft
        anchors.verticalCenter: parent.verticalCenter
        text: root.placeholder
        color: root.placeholderHalo && !Theme.light
               && !Theme.increaseContrast
               ? Qt.rgba(1, 1, 1, 0.88) : Theme.muted
        style: root.placeholderHalo
               ? (Theme.light ? Text.Raised : Text.Outline)
               : Text.Normal
        styleColor: Theme.light ? Theme.menuTextHalo
                                : Qt.rgba(0, 0, 0, 0.65)
        font.weight: root.placeholderHalo && !Theme.light
                     ? Font.DemiBold : Font.Normal
        font.family: Theme.font; font.pixelSize: root.fontSize
        visible: input.text === "" }
    // batch677 F6: bare mode has no capsule border, so keyboard
    // focus shows as a bottom hairline in the focus ring colour.
    Rectangle { id: bareFocusLine
        visible: root.bare && input.activeFocus
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 16; anchors.rightMargin: 16
        anchors.bottom: parent.bottom; anchors.bottomMargin: 4
        height: Theme.keyboardNavigation ? 3 : 2; radius: height / 2
        color: Theme.focusRing }
    // batch677 F4: trailing clear (x) when non-empty, macOS
    // search-field grammar; input keeps right margin for it.
    Rectangle { id: clearButton
        visible: input.text !== "" && root.width >= 90
        width: 20; height: 20; radius: 10; z: 3
        anchors.right: parent.right; anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        color: clearHover.hovered ? Theme.cardHover : Theme.card
        border.color: clearButton.activeFocus ? Theme.focusRing
                                              : Theme.hairline
        border.width: 1
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Clear")
        Accessible.onPressAction: { root.clear()
                                    input.forceActiveFocus() }
        activeFocusOnTab: Theme.keyboardNavigation
        Keys.onSpacePressed: { root.clear()
                               input.forceActiveFocus() }
        Keys.onReturnPressed: { root.clear()
                                input.forceActiveFocus() }
        GlassUI.GlassIcon { name: "x"; width: 10; height: 10
            anchors.centerIn: parent; color: Theme.muted }
        HoverHandler { id: clearHover }
        MouseArea { anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: { root.clear()
                         input.forceActiveFocus() } } }
    // batch677 F5: right-click edit menu, existing shell menu
    // grammar; inapplicable items removed (Pratik Dec 23):
    // Cut/Copy only with a selection, Paste only when the
    // clipboard holds text, Select All only with text.
    function openEditMenu(px, py) {
        var items = []
        if (input.selectedText.length > 0) {
            items.push({ label: qsTr("Cut"), id: "cut",
                         shortcut: "\u2318X" })
            items.push({ label: qsTr("Copy"), id: "copy",
                         shortcut: "\u2318C" }) }
        if (System.clipboardText() !== "")
            items.push({ label: qsTr("Paste"), id: "paste",
                         shortcut: "\u2318V" })
        if (input.text !== "") {
            if (items.length > 0) items.push({ separator: true })
            items.push({ label: qsTr("Select All"), id: "select-all",
                         shortcut: "\u2318A" }) }
        if (items.length === 0) return
        if (Window.window && Window.window.contentItem)
            editMenu.parent = Window.window.contentItem
        editMenu.model = items
        var p = root.mapToItem(null, px, py)
        editMenu.openAt(p.x, p.y)
    }
    GlassUI.GlassContextMenu { id: editMenu
        onTriggered: (index, id) => {
            if (id === "cut") input.cut()
            else if (id === "copy") input.copy()
            else if (id === "paste") input.paste()
            else if (id === "select-all") input.selectAll()
            input.forceActiveFocus() }
        onDismissed: input.forceActiveFocus() }
    MouseArea { anchors.fill: parent; z: 2
        acceptedButtons: Qt.RightButton
        onPressed: mouse => {
            input.forceActiveFocus()
            var pos = input.positionAt(mouse.x - input.x,
                                       mouse.y - input.y)
            if (pos < input.selectionStart
                    || pos > input.selectionEnd)
                input.cursorPosition = pos
            root.openEditMenu(mouse.x, mouse.y) } }
    // Behind the input: clicks on the glyph/padding focus the field,
    // clicks in the text place the cursor / select as usual.
    MouseArea { anchors.fill: parent; z: -1
                cursorShape: Qt.IBeamCursor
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
        var pos = input.positionAt(point.x - input.x, point.y - input.y)
        // Selection only when the pointer is actually inside it.
        if (input.selectedText.length > 0
                && pos >= input.selectionStart
                && pos <= input.selectionEnd)
            return input.selectedText.trim()
        var text = input.text
        // batch677 F9: Unicode word chars (accented/CJK kept),
        // punctuation/space are the boundaries.
        var wordChar = /[^\s.,;:!?()\[\]{}<>"\/\\|@#$%^&*+=~`]/
        var start = pos, end = pos
        while (start > 0 && wordChar.test(text.charAt(start - 1)))
            start--
        while (end < text.length && wordChar.test(text.charAt(end)))
            end++
        return text.substring(start, end)
                   .replace(/^['-]+|['-]+$/g, "") }
    // batch677 F9: middle click is only taken in three-finger
    // mode; otherwise it falls through (primary-selection paste).
    MouseArea { anchors.fill: parent; z: 1
        acceptedButtons: Qt.MiddleButton
        onPressed: mouse => {
            if (root.lookUpMode() !== "Tap with three fingers") {
                mouse.accepted = false; return }
            var w = root.wordAt(Qt.point(mouse.x, mouse.y))
            if (w.length >= 2) root.lookUp(w) } }
    TapHandler {
        acceptedButtons: Qt.LeftButton
        longPressThreshold: 0.6
        onLongPressed: {
            if (root.lookUpMode() !== "Force click with one finger")
                return
            // Press-hold to select/drag-select wins over look-up.
            if (input.selectedText.length === 0) {
                var w = root.wordAt(point.position)
                if (w.length >= 2) root.lookUp(w) } } }
}
