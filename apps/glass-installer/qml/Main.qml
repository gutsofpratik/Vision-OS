import QtQuick
import QtQuick.Window
import QtQuick.Shapes
import GlassUI
import GlassInstaller

// Vision Installer — macOS Setup Assistant grammar, plain flat surface.
// NO logo anywhere (Pratik, Dec 18): type and material carry it.
// Language (180+ locales, searchable, native names) → Welcome
// (privacy + license) → Disk Utility → Account → Region → Summary →
// Installing (% + remaining) → Done. No dry-run, no typed
// confirmation (Pratik, Dec 20): "Erase and Install" is the
// confirmation. Glyph coverage: noto-fonts + noto-fonts-cjk
// package deps; Qt/fontconfig falls back per-glyph from Inter.
GlassWindow {
    id: win
    width: 1280; height: 840; minimumWidth: 1080; minimumHeight: 720
    visible: true
    // Fullscreen + opaque (Pratik, Dec 20): the installer is a
    // plain flat surface, mac Setup Assistant style. A floating
    // transparent window left the desktop wallpaper's blobs/
    // gradient showing all around it -- that WAS the background
    // in his photo, and no in-window rectangle can cover the
    // desktop outside the window. Fullscreen covers the screen;
    // opaque flat colour means no wallpaper/blur bleed through
    // corners or edges either.
    visibility: Window.FullScreen
    resizable: false
    glassControls: false
    title: qsTr("Install Vision")
    color: Theme.dark ? "#1c1c1e" : "#f5f5f7"
    appId: "org.glassos.Installer"; appName: qsTr("Install Vision")
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        if (typeof shotStep !== "undefined") win.step = shotStep
        if (typeof shotDisk !== "undefined") win.diskPath = shotDisk
        // Defaults come from this computer, not a baked-in person:
        // system language + time zone, account fields empty.
        win.language = Installer.systemLanguage
        for (var i = 0; i < Installer.locales.length; i++)
            if (Installer.locales[i].code === win.language)
                win.languageLabel = Installer.locales[i].english
        win.timezone = Installer.systemTimezone
        revealSelected()
        if (win.languageLabel === "English (United States)" && win.language !== "en_US")
            win.languageLabel = win.language
        Qt.callLater(win.focusStep)
    }
    LayoutMirroring.enabled: rtl
    LayoutMirroring.childrenInherit: true
    Accessible.role: Accessible.Window
    Accessible.name: title
    Shortcut { sequence: "Escape"; onActivated: {
        if (win.ctxItems.length > 0) win.ctxItems = []
        else if (win.diskOpKind !== "") win.diskOpKind = ""
        else if (win.step > 0 && win.step < 6) win.back() } }
    function focusStep() {
        if (diskOpKind !== "") { sheetCancel.forceActiveFocus(); return }
        if (step === 0) { langSearch.focusInput(); syncLang() }
        else if (step === 1) agreeCheck.forceActiveFocus()
        else if (step === 2) continueButton.forceActiveFocus()
        else if (step === 3) fullNameField.focusInput()
        else if (step === 4) { tzSearch.focusInput(); syncTz() }
        else if (step === 5) continueButton.forceActiveFocus()
        else if (step === 6) logBtn.forceActiveFocus()
        else if (step === 7) restartBtn.forceActiveFocus()
    }
    function syncLang() { for (var i=0;i<filteredLocales.length;i++) if (filteredLocales[i].code===language) { langList.currentIndex=i; langList.positionViewAtIndex(i, ListView.Center); return } }
    function syncTz() { for (var i=0;i<filteredZones.length;i++) if (filteredZones[i]===timezone) { tzList.currentIndex=i; tzList.positionViewAtIndex(i, ListView.Center); return } }
    function openCtx(items, item, x, y) { var pt=item.mapToItem(win,x,y); ctxX=Math.min(pt.x, win.width-220); ctxY=Math.min(pt.y, win.height-40*items.length-16); ctxItems=items }
    property int step: 0
    property int prevStep: 0
    // Alignment grid (4 px base, Theme space scale): one content column,
    // one label column, one inset — every step, header and footer share
    // them, so nothing drifts between screens. Type ramp: 11 eyebrow /
    // 12 caption / 13 secondary / 14 body / 15 lead / 17 row title /
    // 24 sheet title / 36 screen title. Motion: Theme tokens only
    // (hover 80 ms, press 80 ms @ 0.98, fade 140 ms, spring 320 ms);
    // Reduce Motion collapses travel to a 100 ms opacity fade.
    readonly property int contentW: 780
    readonly property int inset: 20        // card/row inner inset
    readonly property int labelW: 192      // form label column
    readonly property int fieldX: 212      // inset + labelW
    readonly property int rowH: 56         // form / summary row
    readonly property int gap: 16          // section gap inside a step
    property string language: "en_US"
    property string languageLabel: "English (United States)"
    property string langQuery: ""
    property bool agreed: false
    property string diskPath: ""
    property string diskLabel: ""
    property var diskObj: null
    // Plain reason shown when an unselectable disk is clicked
    // (only the live install medium is unselectable) — never a
    // silently dead Continue (Pratik, Dec 20).
    property string diskNotice: ""
    property string partPath: ""
    property string partLabel: ""
    property double partSizeBytes: 0
    property double lastNavMs: 0
    property var ctxItems: []
    property real ctxX: 0; property real ctxY: 0
    readonly property bool rtl: /^(ar|he|fa|ur|ps|sd|yi)(_|$)/.test(language)
    readonly property double maxOpGiB: Math.max(1, Math.floor(((sheetKind === "resize" && partSizeBytes > 0) ? partSizeBytes : (diskObj ? diskObj.sizeBytes : 0)) / 1073741824))
    readonly property bool sheetApplyEnabled: diskPath.length > 0 && (sheetKind !== "add" || opName.trim().length > 0) && ((sheetKind !== "add" && sheetKind !== "resize") || (opSize >= 1 && opSize <= maxOpGiB)) && ((sheetKind !== "delete" && sheetKind !== "resize" && sheetKind !== "merge") || partPath.length > 0)
    property string fullName: ""
    property string username: ""
    property string password: ""
    property string password2: ""
    property string hint: ""
    property string avatarColor: "#0a84ff"
    property string timezone: "UTC"
    property string tzQuery: ""
    property string keyboard: "English (US)"
    property bool showLog: false
    // Done-screen restart: first click warns when the install
    // media is still attached (firmware may boot it again --
    // Pratik, Dec 21 19:54 IST), second click restarts anyway.
    property bool restartWarned: false
    property string diskOpKind: ""
    property string sheetKind: ""
    onDiskOpKindChanged: if (diskOpKind !== "") { sheetKind = diskOpKind; opSize = Math.min(Math.max(1, opSize), maxOpGiB); Qt.callLater(focusStep) }
    property double opSize: 32
    property string opName: "Vision"
    readonly property var stepNames: [qsTr("Language"), qsTr("Welcome"),
        qsTr("Disk Utility"), qsTr("Account"), qsTr("Region"),
        qsTr("Summary"), qsTr("Installing"), qsTr("Done")]
    readonly property var titles: [
        qsTr("Select your language"), qsTr("Welcome"),
        qsTr("Select a disk"), qsTr("Create your account"),
        qsTr("Region & keyboard"), qsTr("Summary"),
        qsTr("Installing Vision"), qsTr("Vision is installed")]
    readonly property var subtitles: [
        qsTr("This is the language Vision will use. You can change it later in Settings."),
        qsTr("A few things to know before we begin."),
        qsTr("Vision will be installed on the disk you select. Use Disk Utility to erase or repartition first if you need to."),
        qsTr("This account is the administrator of this computer."),
        qsTr("Your time zone sets the clock and calendar."),
        qsTr("Review everything before anything is written."),
        qsTr("Your computer will restart when installation finishes."),
        qsTr("Remove the install media, then restart.")]
    // batch822-search-helpers-begin
    // Search normaliser (batch819 F5/F6): fold diacritics so
    // "espanol" finds Espanol, treat _ - / as spaces so typing
    // the displayed "new york" matches America/New_York, and
    // require every query token to match (word order free).
    function foldSearch(v) {
        return (v || "").toString().normalize("NFD")
            .replace(/[\u0300-\u036f]/g, "").toLowerCase()
            .replace(/[_\-\/]+/g, " ").replace(/\s+/g, " ").trim()
    }
    function searchTokens(q) {
        var f = foldSearch(q)
        return f.length > 0 ? f.split(" ") : []
    }
    function searchMatches(haystacks, q) {
        var toks = searchTokens(q)
        if (toks.length === 0) return true
        var hay = " " + haystacks.map(function(h) {
            return foldSearch(h) }).join(" ") + " "
        for (var i = 0; i < toks.length; i++)
            if (hay.indexOf(toks[i]) < 0) return false
        return true
    }
    // Rank: exact code, then native prefix, english prefix,
    // country prefix, then any other match (batch819 F6) --
    // short queries no longer flood in list order.
    function localeRank(l, q) {
        var f = foldSearch(q)
        if (f.length === 0) return 4
        if (foldSearch(l.code) === f) return 0
        if (foldSearch(l.native).indexOf(f) === 0) return 1
        if (foldSearch(l.english).indexOf(f) === 0) return 2
        if (foldSearch(l.country).indexOf(f) === 0) return 3
        return 4
    }
    // batch822-search-helpers-end
    readonly property var filteredLocales: {
        var scored = []
        for (var i = 0; i < Installer.locales.length; i++) {
            var l = Installer.locales[i]
            if (searchMatches([l.native, l.english, l.country, l.code],
                              langQuery))
                scored.push({ item: l, rank: localeRank(l, langQuery),
                              order: i })
        }
        if (searchTokens(langQuery).length > 0)
            scored.sort(function(a, b) {
                return a.rank !== b.rank ? a.rank - b.rank
                                         : a.order - b.order })
        return scored.map(function(e) { return e.item })
    }
    readonly property var filteredZones: {
        var out = []
        for (var i = 0; i < Installer.timezones.length; i++) {
            var z = Installer.timezones[i]
            // Match the raw id AND the displayed form (F5).
            if (searchMatches([z, z.split("_").join(" ")], tzQuery))
                out.push(z)
        }
        if (timezone.length > 0 && out.indexOf(timezone) < 0
                && searchMatches([timezone,
                                  timezone.split("_").join(" ")],
                                 tzQuery))
            out.unshift(timezone)
        return out
    }
    readonly property int strength: password.length === 0 ? 0
        : password.length < 8 ? 1
        : (/[0-9]/.test(password) && /[A-Z]/.test(password)
           && password.length >= 10) ? 3 : 2
    readonly property bool canContinue:
        step === 0 ? language.length > 0
        : step === 1 ? agreed
        : step === 2 ? diskPath.length > 0
        : step === 3 ? fullName.length > 0 && Installer.validUsername(username)
                       && password.length >= 8 && password === password2
        : step === 4 ? true
        : step === 5 ? true
        : false
    function suggestUsername() {
        if (username.length > 0) return
        username = fullName.toLowerCase().replace(/[^a-z ]/g, "")
                           .trim().split(" ")[0] || ""
    }
    function back() { var now=Date.now(); if (now-lastNavMs<400) return; lastNavMs=now; if (step>0 && step<6) step-- }
    function next() {
        var now = Date.now(); if (now - lastNavMs < 400 || !canContinue) return
        lastNavMs = now
        if (step === 5) {
            step = 6
            Installer.startInstall2(diskPath, fullName, username, password,
                hint, avatarColor, timezone, language, keyboard)
        } else if (step < 5) step++
    }
    onStepChanged: { enterAnim.restart(); prevStep = step
                     revealSelected(); Qt.callLater(focusStep) }
    // batch819 F8: selected language/zone starts revealed, not
    // filtered out or off-screen; stale queries are kept (Back
    // returns to the same search) but the current row is synced
    // to the selection whenever it is in the filtered list.
    function revealSelected() {
        if (step === 0) {
            for (var i = 0; i < filteredLocales.length; i++)
                if (filteredLocales[i].code === language) {
                    langList.currentIndex = i
                    langList.positionViewAtIndex(i, ListView.Center)
                    return
                }
            langList.currentIndex = filteredLocales.length > 0 ? 0 : -1
        } else if (step === 4) {
            for (var j = 0; j < filteredZones.length; j++)
                if (filteredZones[j] === timezone) {
                    tzList.currentIndex = j
                    tzList.positionViewAtIndex(j, ListView.Center)
                    return
                }
            tzList.currentIndex = filteredZones.length > 0 ? 0 : -1
        }
    }
    function selectCurrentLanguage() {
        if (langList.currentIndex >= 0
                && langList.currentIndex < filteredLocales.length) {
            var l = filteredLocales[langList.currentIndex]
            language = l.code; languageLabel = l.english
        }
    }
    function selectCurrentZone() {
        if (tzList.currentIndex >= 0
                && tzList.currentIndex < filteredZones.length)
            timezone = filteredZones[tzList.currentIndex]
    }
    Connections {
        target: Installer
        function onStateChanged() {
            // Failure must show the real error, never a bare
            // "Installation failed" (Pratik, Dec 20).
            if (Installer.failed) win.showLog = true
            if (Installer.finished && win.step === 6) win.step = 7
            if (Installer.finished && win.diskOpKind !== "")
                Installer.refreshDisks()
        }
        function onDisksChanged() {
            if (Installer.disksError.length > 0 && win.diskPath.length > 0) {
                win.diskPath = ""; win.diskObj = null; win.diskLabel = ""
                win.partPath = ""; win.partLabel = ""; win.partSizeBytes = 0
                win.diskNotice = Installer.disksError
            }
            if (win.diskPath.length === 0) return
            var diskVanished = true, partVanished = win.partPath.length > 0
            for (var i = 0; i < Installer.disks.length; i++)
                if (Installer.disks[i].path === win.diskPath) {
                    diskVanished = false
                    var d = Installer.disks[i]
                    win.diskObj = d; win.diskLabel = d.identityText
                    if (!d.selectable) {
                        win.diskPath = ""; win.diskObj = null; win.diskLabel = ""
                        win.partPath = ""; win.partLabel = ""; win.partSizeBytes = 0
                        win.diskNotice = d.refusal; return
                    }
                    for (var j = 0; j < d.partitions.length; j++)
                        if (d.partitions[j].path === win.partPath) {
                            partVanished = false
                            win.partLabel = d.partitions[j].name
                            win.partSizeBytes = d.partitions[j].sizeBytes
                        }
                }
            if (diskVanished) {
                win.diskPath = ""; win.diskObj = null; win.diskLabel = ""
                win.partPath = ""; win.partLabel = ""; win.partSizeBytes = 0
                win.diskNotice = qsTr("The selected disk was removed. Select a disk to continue.")
            } else if (partVanished) {
                win.partPath = ""; win.partLabel = ""; win.partSizeBytes = 0
                win.diskNotice = qsTr("The selected partition was removed.")
            }
        }
    }

    // Plain clean background (Pratik Dec 20): no blobs, no wash,
    // no gradient, no glass backdrop -- one flat surface filling
    // the whole fullscreen window (z above the GlassWindow body,
    // below the panel). Same colour as the window itself, so
    // there is no second tone anywhere behind the content.
    Rectangle { anchors.fill: parent; z: -1
                color: Theme.dark ? "#1c1c1e" : "#f5f5f7" }

    component PillButton: Rectangle {
        id: pillRoot
        property string label: ""
        property bool primary: false
        property bool danger: false
        property bool enabled: true
        signal clicked()
        activeFocusOnTab: enabled && visible
        Accessible.role: Accessible.Button
        Accessible.name: label
        Accessible.focusable: enabled && visible
        Accessible.onPressAction: if (enabled) clicked()
        Keys.onSpacePressed: event => { if (enabled) clicked(); event.accepted = true }
        Keys.onReturnPressed: event => { if (enabled) clicked(); event.accepted = true }
        Keys.onEnterPressed: event => { if (enabled) clicked(); event.accepted = true }
        implicitWidth: pillText.implicitWidth + 48; implicitHeight: 40
        radius: 20
        scale: pillArea.pressed && enabled && !Theme.reduceMotion
               ? Theme.pressScale : 1
        Behavior on scale { NumberAnimation { duration: Theme.pressMs
                                              easing.type: Easing.OutCubic } }
        Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
        Behavior on border.color { ColorAnimation { duration: Theme.hoverMs } }
        color: !enabled ? Theme.disabledFill
             : danger ? (pillArea.containsMouse
                         ? Qt.lighter(Theme.danger, 1.10) : Theme.danger)
             : primary ? (pillArea.containsMouse ? Qt.lighter(Theme.accent, 1.12)
                                                 : Theme.accent)
             : (pillArea.containsMouse ? Theme.capsuleHover : Theme.capsule)
        border.width: activeFocus && enabled ? 2 : 1
        border.color: activeFocus && enabled ? Theme.focusRing
                    : primary || danger ? "transparent" : Theme.hairline
        Text { id: pillText; anchors.centerIn: parent; text: parent.label
               color: !parent.enabled ? Theme.disabledText
                    : (parent.primary || parent.danger) ? "white" : Theme.text
               font.family: Theme.font; font.pixelSize: 14
               font.weight: Font.DemiBold }
        MouseArea { id: pillArea; anchors.fill: parent; hoverEnabled: true
                    enabled: parent.enabled
                    cursorShape: parent.enabled ? Qt.PointingHandCursor
                                                : Qt.ArrowCursor
                    onClicked: parent.clicked() }
    }
    component SearchField: Rectangle {
        id: searchRoot
        property alias text: searchInput.text
        property string placeholder: ""
        // batch819 F2: AT name per call site (language vs zone
        // must be distinguishable); placeholder is visual only.
        property string accessibleName: placeholder
        signal moveRequested(int delta)
        signal confirmRequested()
        // batch819 F3: clear is focus-or-hover only (mac /
        // GlassTextField grammar), space stays reserved.
        readonly property bool _showClear: searchInput.text.length > 0
            && searchRoot.enabled
            && (searchInput.activeFocus || hoverArea.containsMouse)
        function clearSearch() {
            searchInput.text = ""
            searchInput.forceActiveFocus()
        }
        function focusInput() { searchInput.forceActiveFocus() }
        // Edit-menu compat: GlassWindow Edit fallback calls these
        // on the focused item (batch819 F4).
        function copy() { searchInput.copy() }
        function cut() { searchInput.cut() }
        function paste() { searchInput.paste() }
        function selectAll() { searchInput.selectAll() }
        function undo() { searchInput.undo() }
        function redo() { searchInput.redo() }
        height: 44; radius: 22; clip: true
        // batch819 F7: mirror magnifier/margins/clear in RTL.
        LayoutMirroring.enabled:
            Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        color: !searchRoot.enabled ? Theme.disabledCapsule
             : searchInput.activeFocus ? Theme.content
             : hoverArea.containsMouse ? Theme.capsuleHover
                                       : Theme.capsule
        // batch819 F8: real 2px focus ring + glow (GlassTextField
        // grammar), not the old dead 1:1 ternary.
        border.width: searchInput.activeFocus && searchRoot.enabled ? 2 : 1
        border.color: searchInput.activeFocus && searchRoot.enabled
                      ? Theme.accent : Theme.hairline
        Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
        Behavior on border.color { ColorAnimation { duration: Theme.hoverMs } }
        Rectangle { anchors.fill: parent; anchors.margins: 2
                    radius: searchRoot.radius - 2; color: "transparent"
                    border.width: 3
                    border.color: Qt.rgba(Theme.accent.r, Theme.accent.g,
                                          Theme.accent.b, 0.28)
                    visible: searchInput.activeFocus && searchRoot.enabled
                    z: -1 }
        Rectangle { x: 17; anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: -2
                    width: 13; height: 13; radius: 7; color: "transparent"
                    border.width: 2
                    border.color: searchRoot.enabled ? Theme.muted
                                                     : Theme.disabledText }
        Rectangle { x: 28; y: parent.height / 2 + 4
                    width: 8; height: 2; radius: 1
                    color: searchRoot.enabled ? Theme.muted
                                              : Theme.disabledText
                    rotation: 45; transformOrigin: Item.Left }
        TextInput { id: searchInput; anchors.fill: parent
                    anchors.leftMargin: 44; anchors.rightMargin: 40
                    verticalAlignment: TextInput.AlignVCenter; clip: true
                    enabled: searchRoot.enabled
                    selectByMouse: true
                    maximumLength: 128
                    color: searchRoot.enabled ? Theme.text
                                              : Theme.disabledText
                    font.family: Theme.font
                    font.pixelSize: 15; activeFocusOnTab: searchRoot.enabled
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.text
                    Accessible.role: Accessible.EditableText
                    Accessible.name: searchRoot.accessibleName
                    // batch819 F1/F3: Down/Up move into results,
                    // Return confirms, Esc clears then defocuses.
                    Keys.onDownPressed: searchRoot.moveRequested(1)
                    Keys.onUpPressed: searchRoot.moveRequested(-1)
                    Keys.onEscapePressed: {
                        if (searchInput.text.length > 0)
                            searchRoot.clearSearch()
                        else
                            searchInput.focus = false
                    }
                    onAccepted: searchRoot.confirmRequested() }
        Rectangle { id: clearDisc
                    visible: searchRoot._showClear
                    anchors.right: parent.right; anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: 24; height: 24; radius: 12
                    // batch819 F8: clear strengthens under IC.
                    color: Theme.increaseContrast
                           ? (Theme.dark ? Qt.rgba(1, 1, 1, 0.38)
                                         : Qt.rgba(0, 0, 0, 0.28))
                           : Theme.off
                    opacity: clearArea.containsMouse ? 1 : 0.75
                    scale: clearArea.pressed && !Theme.reduceMotion
                           ? Theme.pressScale : 1
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.hoverMs } }
                    Behavior on scale { NumberAnimation {
                        duration: Theme.pressMs
                        easing.type: Easing.OutCubic } }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Clear search")
                    Accessible.focusable: searchRoot._showClear
                    Accessible.onPressAction: searchRoot.clearSearch()
            Text { anchors.centerIn: parent; text: "\u2715"
                   Accessible.ignored: true
                   color: Theme.text
                   font.family: Theme.font; font.pixelSize: 11; font.weight: Font.Bold }
            MouseArea { id: clearArea; anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.ArrowCursor
                        onClicked: searchRoot.clearSearch() } }
        Text { visible: searchInput.text.length === 0
               anchors.left: parent.left; anchors.leftMargin: 44
               anchors.right: parent.right; anchors.rightMargin: 40
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight
               Accessible.ignored: true
               text: searchRoot.placeholder
               color: searchRoot.enabled ? Theme.muted
                                         : Theme.disabledText
               font.family: Theme.font; font.pixelSize: 15 }
        // batch819 F4: whole capsule is I-beam + hover; press
        // falls through to the input (NoButton) so clicking the
        // magnifier/padding focuses and places the caret.
        MouseArea { id: hoverArea; anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.NoButton
                    cursorShape: searchRoot.enabled ? Qt.IBeamCursor
                                                    : Qt.ArrowCursor }
    }
    // Grouped card (testing499 F1-F6): rounded clip + hairline
    // live HERE so all 9 call sites inherit them. QML clip is
    // rectangular, so full-bleed square children (selected
    // language/region rows, account focus rect) poked past the
    // radius-16 corners and painted over the border. Content is
    // rectangular-clipped by default (no-clip welcome/account/
    // summary/sheet sites spilled overflowing children), the
    // four corners outside the arc are cut out in the flat
    // installer background colour (this window is a plain flat
    // surface by design, see header -- no glass/wallpaper
    // behind a card), and the hairline is an overlay above the
    // content. Fill is installer-local: Theme.grouped follows
    // the Clear/Tinted glassAlpha slider, which must not move
    // a flat installer card; values match grouped at Clear
    // (dark 0.06 / light 0.049) and its solid RT/IC step.
    component GroupCard: Item {
        id: card
        default property alias content: contentItem.data
        property alias color: bg.color
        property alias border: borderRect.border
        readonly property real radius:
            Math.max(0, Math.min(16, width / 2, height / 2))
        clip: true
        // Decorative container: no unnamed AT node per card;
        // children keep their own accessibility.
        Accessible.ignored: true
        // Sane floor (one summary row) instead of bare 0x0;
        // every call site sets both dims explicitly. Radius
        // above clamps on tiny cards; negative height formulas
        // paint nothing (radius 0, clipped) without breaking
        // the caller's binding by assigning width/height here.
        implicitWidth: 320; implicitHeight: 56
        Rectangle {
            id: bg; anchors.fill: parent; radius: card.radius
            color: !card.enabled
                ? (Theme.dark ? Qt.rgba(1, 1, 1, 0.03)
                              : Qt.rgba(0, 0, 0, 0.025))
                : Theme.solidGlass
                ? (Theme.dark ? "#292929" : "#f0f0f2")
                : (Theme.dark ? Qt.rgba(1, 1, 1, 0.06)
                              : Qt.rgba(0, 0, 0, 0.049))
        }
        Item {
            id: contentItem; anchors.fill: parent; clip: true
            opacity: card.enabled ? 1 : 0.6
        }
        // Corner cutouts: area outside the quarter arc, in the
        // flat window background, above content.
        Repeater {
            model: 4
            Shape {
                required property int index
                readonly property bool isRight: index % 2 === 1
                readonly property bool isBottom: index >= 2
                width: card.radius; height: card.radius; z: 2
                x: isRight ? card.width - width : 0
                y: isBottom ? card.height - height : 0
                ShapePath {
                    fillColor: Theme.dark ? "#1c1c1e" : "#f5f5f7"
                    strokeWidth: 0; strokeColor: "transparent"
                    startX: isRight ? card.radius : 0
                    startY: isBottom ? card.radius : 0
                    PathLine {
                        x: isRight ? 0 : card.radius
                        y: isBottom ? card.radius : 0 }
                    PathArc {
                        x: isRight ? card.radius : 0
                        y: isBottom ? 0 : card.radius
                        radiusX: card.radius; radiusY: card.radius
                        direction: (isRight === isBottom)
                            ? PathArc.Counterclockwise
                            : PathArc.Clockwise }
                    PathLine {
                        x: isRight ? card.radius : 0
                        y: isBottom ? card.radius : 0 }
                }
            }
        }
        Rectangle {
            id: borderRect; anchors.fill: parent; z: 3
            radius: card.radius; color: "transparent"
            border.width: 1
            border.color: card.enabled ? Theme.hairline
                                       : Theme.disabledGlyph
        }
    }
    component FieldRow: Item {
        id: fieldRow
        property string label: ""
        property alias text: rowInput.text
        property string placeholder: ""
        // Strict bools (testing459 F7): a stringly "false" from
        // any data boundary must never coerce to true and show
        // Show on a plain row or render a password in plain.
        property var secret: false
        property var revealed: false
        onSecretChanged: if (typeof secret !== "boolean") secret = false
        onRevealedChanged: if (typeof revealed !== "boolean")
                               revealed = false
        signal edited()
        signal accepted()
        signal escaped()
        function focusInput() { rowInput.forceActiveFocus() }
        // Narrow rows stack label over field (F6); the 780px
        // account card and 480px sheet keep the side-by-side
        // mac form exactly as before.
        readonly property bool _stacked: width < 420
        readonly property real _ancestorOpacity: {
            var o = 1
            var p = parent
            while (p) { o *= p.opacity; p = p.parent }
            return o
        }
        readonly property bool _live: _ancestorOpacity > 0.01
        property bool _keyEdit: false
        property bool _cleaning: false
        height: _stacked ? 72 : win.rowH
        opacity: enabled ? 1 : Theme.menuDisabledOpacity
        // A revealed password never survives leaving the row
        // (F3): hide/show of the step or focus moving on
        // re-hides it; input<->Show transfer keeps it.
        onVisibleChanged: revealed = false
        function _rehideIfLeft() {
            Qt.callLater(function() {
                if (!rowInput.activeFocus && !showBtn.activeFocus)
                    fieldRow.revealed = false
            })
        }
        Rectangle { anchors.fill: parent; radius: 16
                    color: rowInput.activeFocus ? Theme.hover
                                                : "transparent"
                    Behavior on color { ColorAnimation {
                        duration: Theme.hoverMs } } }
        // Label / row background click focuses the field like
        // a mac form (F4); right/middle are swallowed (no
        // invented menu), wheel falls through to the page.
        MouseArea { anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                     | Qt.MiddleButton
                    onClicked: function(mouse) {
                        if (mouse.button === Qt.LeftButton
                                && fieldRow.enabled && fieldRow._live)
                            rowInput.forceActiveFocus()
                    } }
        Text { x: win.inset
               y: fieldRow._stacked ? 6 : (parent.height - height) / 2
               width: fieldRow._stacked
                          ? Math.max(0, parent.width - win.inset * 2)
                          : win.labelW
               text: parent.label; color: Theme.text; elide: Text.ElideRight
               font.family: Theme.font; font.pixelSize: 14
               Accessible.ignored: true }
        TextInput { id: rowInput
                    x: fieldRow._stacked ? win.inset : win.fieldX
                    y: fieldRow._stacked ? 32
                                         : (parent.height - height) / 2
                    width: Math.max(0, parent.width - x - win.inset
                           - (fieldRow.secret ? 52 : 0))
                    clip: true
                    enabled: fieldRow.enabled && fieldRow._live
                    echoMode: fieldRow.secret && !fieldRow.revealed
                                  ? TextInput.Password
                                  : TextInput.Normal
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: 14; activeFocusOnTab: true
                    Accessible.role: Accessible.EditableText
                    Accessible.name: fieldRow.label
                    Accessible.description: fieldRow.secret
                        ? (fieldRow.revealed
                               ? qsTr("password, shown")
                               : qsTr("password, hidden"))
                        : fieldRow.placeholder
                    onActiveFocusChanged: {
                        if (activeFocus) Theme.noteFocusArrival()
                        else fieldRow._rehideIfLeft()
                    }
                    Keys.onPressed: function(event) {
                        Theme.noteKeyboard()
                        if (event.key === Qt.Key_Return
                                || event.key === Qt.Key_Enter) {
                            fieldRow.accepted()
                            event.accepted = true
                        } else if (event.key === Qt.Key_Escape) {
                            fieldRow.escaped()
                            event.accepted = true
                        } else {
                            fieldRow._keyEdit = true
                            Qt.callLater(function() {
                                fieldRow._keyEdit = false })
                        }
                    }
                    onTextChanged: {
                        // Single-line account fields (F8): strip
                        // newline/tab and bidi controls so what
                        // is shown is what account creation gets.
                        if (!fieldRow._cleaning) {
                            var clean = text.replace(
                                /[\r\n\t\u061c\u200e\u200f\u202a-\u202e\u2066-\u2069]/g,
                                "")
                            if (clean !== text) {
                                fieldRow._cleaning = true
                                text = clean
                                fieldRow._cleaning = false
                            }
                        }
                        // edited() is user typing only (F9), so a
                        // programmatic text: binding write cannot
                        // re-enter onEdited/suggestUsername.
                        if (fieldRow._keyEdit && activeFocus) {
                            fieldRow._keyEdit = false
                            fieldRow.edited()
                        }
                    } }
        Text { visible: rowInput.text.length === 0
               x: rowInput.x; y: rowInput.y
               width: rowInput.width; elide: Text.ElideRight
               text: parent.placeholder; color: Theme.muted
               font.family: Theme.font; font.pixelSize: 14
               Accessible.ignored: true }
        // Show/hide: a mistyped symbol must be visible before
        // install, not discovered at the login screen
        // (Pratik, Dec 21 20:03 IST). Keyboard reachable with
        // a focus ring and AT name (F1/F2), Space fires on
        // release and Esc cancels, like a mac button.
        Item { id: showBtn
               visible: fieldRow.secret
               width: showText.implicitWidth + 16; height: 28
               anchors.right: parent.right
               anchors.rightMargin: win.inset - 8
               y: fieldRow._stacked ? 26
                                    : (parent.height - height) / 2
               activeFocusOnTab: fieldRow.secret && fieldRow._live
               Accessible.role: Accessible.Button
               Accessible.name: fieldRow.revealed
                                    ? qsTr("Hide password")
                                    : qsTr("Show password")
               Accessible.description: fieldRow.label
               property bool _spaceHeld: false
               onActiveFocusChanged: {
                   if (activeFocus) Theme.noteFocusArrival()
                   else { _spaceHeld = false
                          fieldRow._rehideIfLeft() }
               }
               Keys.onPressed: function(event) {
                   Theme.noteKeyboard()
                   if (event.key === Qt.Key_Space
                           && !event.isAutoRepeat) {
                       _spaceHeld = true; event.accepted = true
                   } else if (event.key === Qt.Key_Return
                           || event.key === Qt.Key_Enter) {
                       fieldRow.revealed = !fieldRow.revealed
                       event.accepted = true
                   } else if (event.key === Qt.Key_Escape) {
                       _spaceHeld = false; event.accepted = true
                   }
               }
               Keys.onReleased: function(event) {
                   if (event.key === Qt.Key_Space && _spaceHeld) {
                       _spaceHeld = false
                       fieldRow.revealed = !fieldRow.revealed
                       event.accepted = true
                   }
               }
               Rectangle { anchors.fill: parent; radius: 8
                           color: "transparent"
                           border.width: 2
                           border.color: Theme.accent
                           visible: showBtn.activeFocus
                                    && Theme.keyboardNavigation }
               Text { id: showText; anchors.centerIn: parent
                      text: fieldRow.revealed ? qsTr("Hide")
                                              : qsTr("Show")
                      color: Theme.accent; font.family: Theme.font
                      font.pixelSize: 13; font.weight: Font.DemiBold
                      Accessible.ignored: true }
               MouseArea { anchors.fill: parent
                           enabled: fieldRow._live
                           cursorShape: Qt.PointingHandCursor
                           onClicked: fieldRow.revealed
                                          = !fieldRow.revealed } }
    }
    // Item root, not Row: the full-row MouseArea needs anchors.fill,
    // which is illegal for a Row child ("Row will not function" and
    // the row misplaces in its Column). Row carries box + label only.
    component Check: Item {
        id: checkRoot
        property string label: ""
        property string requiredHint: ""
        property bool checked: false
        property bool enabled: true
        signal toggled(bool value)
        // batch807 (Testing batch804 F1-F8): mac Setup Assistant
        // checkbox grammar on the flat opaque installer surface.
        // Keyboard/AT can agree (F1), IC loads + accentInk (F2),
        // long/RTL labels wrap/mirror (F3), press/drag-off/double
        // semantics read (F4), arrow cursor + 32px hit row (F5),
        // RM gates every Behavior (F6), disabled + required hint
        // (F7), flat solid tokens independent of glassAlpha so
        // Clear/Tinted never shifts the box (F8).
        readonly property bool pressedArmed: checkArea.pressed
                                            && checkArea.containsMouse
                                            && enabled
        readonly property bool showHint: requiredHint.length > 0
                                         && !checked && enabled
        readonly property color flatFill: !enabled ? Theme.disabledFill
            : pressedArmed ? (Theme.dark ? "#3a3a3c" : "#e3e3e8")
            : checkArea.containsMouse && enabled
              ? (Theme.dark ? "#333335" : "#ececf0")
              : (Theme.dark ? "#2c2c2e" : "#ffffff")
        property double lastToggleMs: 0
        function toggle() { if (enabled) toggled(!checked) }
        width: Math.min(checkRow.implicitWidth, win.contentW)
        height: Math.max(32, checkLabel.implicitHeight + 8)
        activeFocusOnTab: checkRoot.enabled
        LayoutMirroring.enabled: Qt.locale().textDirection
                                 === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        Keys.onSpacePressed: event => {
            if (!event.isAutoRepeat) toggle(); event.accepted = true }
        Keys.onReturnPressed: event => {
            if (!event.isAutoRepeat) toggle(); event.accepted = true }
        Keys.onEnterPressed: event => {
            if (!event.isAutoRepeat) toggle(); event.accepted = true }
        Accessible.role: Accessible.CheckBox
        Accessible.name: label.length > 0 ? label : qsTr("Checkbox")
        Accessible.checked: checkRoot.checked
        Accessible.description: showHint ? requiredHint : ""
        Accessible.onPressAction: toggle()
        Rectangle { anchors.fill: parent; anchors.margins: -4
                    radius: 10; color: "transparent"; z: 2
                    border.width: Theme.increaseContrast ? 2 : 1
                    border.color: Theme.focusRing
                    visible: checkRoot.activeFocus && checkRoot.enabled }
        Rectangle { anchors.fill: parent; radius: 8
                    color: Theme.hover
                    visible: checkArea.containsMouse && checkRoot.enabled
                             && !checkRoot.pressedArmed }
        Row { id: checkRow; spacing: 12
              anchors.left: parent.left
              anchors.verticalCenter: parent.verticalCenter
            Rectangle { width: 24; height: 24; radius: 8
                        anchors.verticalCenter: parent.verticalCenter
                        color: !checkRoot.enabled ? Theme.disabledFill
                               : checkRoot.checked
                                 ? (checkRoot.pressedArmed
                                    ? Qt.darker(Theme.accent, 1.15)
                                    : checkArea.containsMouse
                                      ? Qt.lighter(Theme.accent, 1.12)
                                      : Theme.accent)
                                 : checkRoot.flatFill
                        border.width: Theme.increaseContrast ? 2 : 1
                        border.color: checkRoot.checked && checkRoot.enabled
                                      ? Qt.darker(Theme.accent, 1.2)
                                      : (Theme.reduceTransparency || Theme.increaseContrast)
                                        ? (Theme.dark ? Qt.rgba(1,1,1,0.55)
                                                      : Qt.rgba(0,0,0,0.45))
                                        : (Theme.dark ? Qt.rgba(1,1,1,0.32)
                                                      : Qt.rgba(0,0,0,0.28))
                        scale: checkRoot.pressedArmed && !Theme.reduceMotion
                               ? Theme.pressScale : 1
                        Behavior on color { ColorAnimation {
                            duration: Theme.reduceMotion ? 0 : Theme.hoverMs } }
                        Behavior on scale { NumberAnimation {
                            duration: Theme.reduceMotion ? 0 : Theme.pressMs
                            easing.type: Easing.OutCubic } }
                Text { anchors.centerIn: parent; text: "✓"
                       color: checkRoot.enabled ? Theme.accentInk
                                                : Theme.disabledText
                       font.family: Theme.font
                       opacity: checkRoot.checked ? 1 : 0
                       scale: checkRoot.checked || Theme.reduceMotion
                              ? 1 : 0.6
                       Behavior on opacity { NumberAnimation {
                           duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs : Theme.fadeMs } }
                       Behavior on scale { NumberAnimation {
                           duration: Theme.reduceMotion ? 0 : Theme.springMs
                           easing.type: Easing.OutCubic } }
                       font.pixelSize: 13; font.weight: Font.Bold } }
            Text { id: checkLabel; text: checkRoot.label
                   textFormat: Text.PlainText
                   wrapMode: Text.WordWrap
                   width: Math.min(implicitWidth,
                                   win.contentW - 36
                                   - (checkRoot.showHint
                                      ? hintLabel.implicitWidth + 20 : 0))
                   color: !checkRoot.enabled ? Theme.disabledText
                          : Theme.text
                   opacity: checkRoot.pressedArmed ? 0.7 : 1
                   anchors.verticalCenter: parent.verticalCenter
                   font.family: Theme.font; font.pixelSize: 14 }
            Text { id: hintLabel; visible: checkRoot.showHint
                   text: checkRoot.requiredHint
                   textFormat: Text.PlainText
                   color: Theme.muted
                   anchors.verticalCenter: parent.verticalCenter
                   font.family: Theme.font; font.pixelSize: 12 } }
        MouseArea { id: checkArea; anchors.fill: parent; hoverEnabled: true
                    enabled: checkRoot.enabled
                    acceptedButtons: Qt.LeftButton
                    cursorShape: Qt.ArrowCursor
                    onWheel: wheel => { wheel.accepted = false }
                    onClicked: {
                        checkRoot.forceActiveFocus()
                        // Double-click must not flip twice and flicker
                        // Agree and Continue (F4).
                        var now = Date.now()
                        if (now - checkRoot.lastToggleMs < 300) return
                        checkRoot.lastToggleMs = now
                        checkRoot.toggle() } }
    }

    // ---- centred panel: opaque flat, NOT frosted glass ----
    // Was translucent glass (0.58/0.62 alpha + specular rim) over
    // the background -- the last glass layer in the installer.
    // Now the same flat colour as the background; only the
    // hairline border marks the panel, mac Setup Assistant style.
    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(parent.width - 96, 940)
        height: Math.min(parent.height - 96, 760)
        radius: 24
        color: Theme.dark ? "#1c1c1e" : "#f5f5f7"
        border.width: 1; border.color: Theme.hairline
        Row {
            anchors.top: parent.top; anchors.topMargin: 28
            anchors.horizontalCenter: parent.horizontalCenter; spacing: 6
            Repeater { model: 8
                Rectangle { required property int index
                    Accessible.role: Accessible.ProgressBar
                    Accessible.name: win.stepNames[index]
                    Accessible.description: qsTr("Step %1 of 8").arg(index + 1)
                    width: index === win.step ? 34 : 18; height: 5; radius: 3
                    color: index <= win.step ? Theme.accent : Theme.off
                    Behavior on width { NumberAnimation {
                        duration: Theme.reduceMotion ? 0 : Theme.springMs
                        easing.type: Easing.OutCubic } }
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } } } }
        }
        Column {
            anchors.top: parent.top; anchors.topMargin: 52
            anchors.horizontalCenter: parent.horizontalCenter
            width: win.contentW; spacing: 8
            Text { anchors.horizontalCenter: parent.horizontalCenter
                   text: win.stepNames[win.step].toUpperCase()
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: 11; font.weight: Font.Bold
                   font.letterSpacing: 1.6 }
            Text { anchors.horizontalCenter: parent.horizontalCenter
                   height: 44; verticalAlignment: Text.AlignVCenter
                   text: win.step === 6 && Installer.failed
                         ? qsTr("Installation failed") : win.titles[win.step]
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: 32; font.weight: Font.Bold }
            Text { anchors.horizontalCenter: parent.horizontalCenter
                   width: 640; height: 40
                   horizontalAlignment: Text.AlignHCenter
                   verticalAlignment: Text.AlignTop
                   wrapMode: Text.WordWrap
                   text: win.subtitles[win.step]
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: 15; lineHeight: 1.35 }
        }
        Item {
            id: stage
            anchors.top: parent.top; anchors.topMargin: 192
            anchors.bottom: parent.bottom; anchors.bottomMargin: 92
            anchors.horizontalCenter: parent.horizontalCenter
            width: win.contentW; opacity: 1
            transform: Translate { id: stageShift; x: 0; y: 0 }
            ParallelAnimation {
                id: enterAnim
                NumberAnimation { target: stage; property: "opacity"
                                  from: 0; to: 1
                                  duration: Theme.reduceMotion
                                            ? Theme.reduceMotionFadeMs
                                            : Theme.fadeMs + 120
                                  easing.type: Easing.OutCubic }
                NumberAnimation { target: stageShift; property: "x"
                                  from: Theme.reduceMotion ? 0
                                        : (win.step >= win.prevStep
                                           ? Theme.paneTravel
                                           : -Theme.paneTravel)
                                  to: 0
                                  duration: Theme.reduceMotion ? 0
                                            : Theme.springMs
                                  easing.type: Easing.OutCubic }
                NumberAnimation { target: stageShift; property: "y"
                                  from: Theme.reduceMotion ? 0 : 8; to: 0
                                  duration: Theme.reduceMotion ? 0
                                            : Theme.springMs
                                  easing.type: Easing.OutCubic }
            }

            // 0 Language — 180+ locales, searchable, native names
            Column { visible: win.step === 0; anchors.fill: parent; spacing: win.gap
                // Already-installed + self-update honesty banner:
                // never silently start fresh when Vision is
                // already on a disk, and show the installer
                // updating itself (Pratik, Dec 21 19:52/19:54).
                Rectangle {
                    id: statusBanner
                    width: parent.width
                    visible: Installer.alreadyInstalled
                             || Installer.selfUpdateState === "checking"
                             || Installer.selfUpdateState === "updating"
                             || Installer.selfUpdateState === "offline"
                    height: visible ? bannerText.implicitHeight + 24 : 0
                    radius: 12
                    color: Installer.alreadyInstalled
                           ? Qt.rgba(1, 0.62, 0.04, 0.16)
                           : Qt.rgba(0.04, 0.52, 1, 0.14)
                    Text {
                        id: bannerText
                        anchors.fill: parent
                        anchors.margins: 12
                        wrapMode: Text.WordWrap
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: 14; lineHeight: 1.35
                        text: Installer.alreadyInstalled
                            ? qsTr("Vision is already installed on this computer. Restart without the installation media to use it — or continue below to install again.")
                            : Installer.selfUpdateText
                    }
                }
                SearchField { id: langSearch; width: parent.width
                    placeholder: qsTr("Search languages and regions…")
                    accessibleName: qsTr("Search languages and regions")
                    onTextChanged: { win.langQuery = text
                                     langList.currentIndex =
                                         langList.count > 0 ? 0 : -1 }
                    onMoveRequested: delta => {
                        if (langList.count > 0) {
                            langList.currentIndex = Math.max(0, Math.min(
                                langList.count - 1,
                                (langList.currentIndex < 0 ? 0
                                     : langList.currentIndex) + delta))
                            langList.positionViewAtIndex(
                                langList.currentIndex, ListView.Contain)
                            langList.forceActiveFocus()
                        }
                    }
                    onConfirmRequested: {
                        win.selectCurrentLanguage()
                        continueButton.forceActiveFocus()
                    } }
                Text { text: qsTr("%1 languages and regions — scroll or search")
                                 .arg(win.filteredLocales.length)
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 12 }
                GroupCard { width: parent.width
                            height: parent.height - 44 - 18 - win.gap * 2
                                    - (statusBanner.visible
                                       ? statusBanner.height + win.gap : 0)
                            clip: true
                    ListView {
                        id: langList; anchors.fill: parent; clip: true
                        model: win.filteredLocales
                        keyNavigationEnabled: true
                        onModelChanged: Qt.callLater(win.syncLang)
                        boundsBehavior: Flickable.StopAtBounds
                        activeFocusOnTab: true
                        Accessible.role: Accessible.List
                        Accessible.name: qsTr("Languages and regions")
                        Keys.onSpacePressed: win.selectCurrentLanguage()
                        Keys.onReturnPressed: {
                            win.selectCurrentLanguage()
                            continueButton.forceActiveFocus()
                        }
                        Keys.onEnterPressed: {
                            win.selectCurrentLanguage()
                            continueButton.forceActiveFocus()
                        }
                        delegate: Rectangle {
                            required property var modelData
                            required property int index
                            width: langList.width; height: win.rowH
                            Accessible.role: Accessible.ListItem
                            Accessible.name: modelData.native + ", "
                                             + modelData.english + ", "
                                             + modelData.country
                            Accessible.selected:
                                win.language === modelData.code
                            Accessible.onPressAction: {
                                win.language = modelData.code
                                win.languageLabel = modelData.english
                                langList.currentIndex = index
                            }
                            color: win.language === modelData.code
                                   ? Theme.selection
                                   : (langArea.containsMouse ? Theme.hover
                                                             : "transparent")
                            border.width: ListView.isCurrentItem
                                          && langList.activeFocus ? 2 : 0
                            border.color: Theme.accent
                            opacity: langArea.pressed ? 0.75 : 1
                            Behavior on color { ColorAnimation {
                                duration: Theme.hoverMs } }
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.pressMs } }
                            Column { x: win.inset; width: 480
                                     anchors.verticalCenter: parent.verticalCenter
                                     spacing: 2
                                Text { text: modelData.native; width: 480
                                       elide: Text.ElideRight
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: 17
                                       font.weight: Font.DemiBold }
                                Text { text: modelData.english; width: 480
                                       elide: Text.ElideRight
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: 12 } }
                            Text { anchors.right: parent.right
                                   anchors.rightMargin: 56
                                   width: 200; elide: Text.ElideRight
                                   horizontalAlignment: Text.AlignRight
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: modelData.country; color: Theme.muted
                                   font.family: Theme.font; font.pixelSize: 13 }
                            Rectangle { visible: win.language === modelData.code
                                anchors.right: parent.right
                                anchors.rightMargin: win.inset
                                anchors.verticalCenter: parent.verticalCenter
                                width: 24; height: 24; radius: 12
                                color: Theme.accent
                                Text { anchors.centerIn: parent; text: "✓"
                                       color: "white"; font.family: Theme.font
                                       font.pixelSize: 13
                                       font.weight: Font.Bold } }
                            Rectangle { anchors.bottom: parent.bottom
                                        x: win.inset
                                        width: parent.width - win.inset * 2
                                        height: 1; color: Theme.separator
                                        visible: index < langList.count - 1 }
                            MouseArea { id: langArea; anchors.fill: parent
                                        hoverEnabled: true
                                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            win.language = modelData.code
                                            win.languageLabel = modelData.english
                                            langList.currentIndex = index
                                        }
                                        onDoubleClicked: {
                                            win.language = modelData.code
                                            win.languageLabel = modelData.english
                                            langList.currentIndex = index
                                            win.next()
                                        } }
                        }
                        Rectangle { anchors.right: parent.right
                                    anchors.rightMargin: 5
                                    y: langList.visibleArea.yPosition * parent.height
                                    width: 5; radius: 3; color: Theme.off
                                    height: Math.max(36,
                                        langList.visibleArea.heightRatio
                                        * parent.height)
                                    visible: langList.contentHeight > parent.height }
                    }
                    Text { anchors.centerIn: parent
                           width: parent.width - win.inset * 2
                           horizontalAlignment: Text.AlignHCenter
                           wrapMode: Text.WordWrap
                           elide: Text.ElideRight
                           maximumLineCount: 3
                           visible: langList.count === 0
                           text: qsTr("No language matches “%1”").arg(win.langQuery)
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 15 }
                }
            }

            // 1 Welcome — privacy + license
            Column { visible: win.step === 1; anchors.fill: parent; spacing: win.gap
                GroupCard { width: parent.width; height: 136
                    Column { anchors.fill: parent; anchors.margins: win.inset
                             spacing: 16
                        Repeater { model: [
                            ["✓", qsTr("Private by design"),
                             qsTr("Your data stays on this computer. The installer collects nothing and creates no online account.")],
                            ["↓", qsTr("Updates you control"),
                             qsTr("Vision updates are checked automatically and installed only when you say so.")] ]
                            Row { required property var modelData; spacing: 16
                                Rectangle { width: 40; height: 40; radius: 12
                                            color: Theme.selection
                                    Text { anchors.centerIn: parent
                                           text: modelData[0]
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: 17 } }
                                Column { width: 684; spacing: 2
                                         anchors.verticalCenter: parent.verticalCenter
                                    Text { text: modelData[1]
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: 15
                                           font.weight: Font.DemiBold }
                                    Text { text: modelData[2]; width: 684
                                           wrapMode: Text.WordWrap
                                           color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: 13
                                           lineHeight: 1.3 } } } } } }
                Text { text: qsTr("Software License Agreement")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 16; font.weight: Font.DemiBold }
                GroupCard { width: parent.width; clip: true
                            // fills stage: 136 card + label + 32 check + gaps
                            height: parent.height - 136 - 24 - 32
                                    - win.gap * 3
                    Flickable { anchors.fill: parent; anchors.margins: win.inset
                                contentHeight: licenseText.height; clip: true
                        Text { id: licenseText; width: 740
                               wrapMode: Text.WordWrap
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 13; lineHeight: 1.4
                               text: qsTr("Vision OS is free and open-source software from Open Horizon Lab, provided under the GNU General Public License v3 or later, together with other open-source components under their own licences (full texts are included in the installed system).\n\nBy installing, you agree to those licences. The software is provided “as is”, without warranty of any kind. Installing will erase the disk you select — make a backup of anything you need first. Open Horizon Lab is not responsible for data loss.\n\nVision and Open Horizon Lab are trademarks of their owner. This software is not affiliated with Apple Inc.") } } }
                Check { id: agreeCheck; label: qsTr("I have read and agree to the Software License Agreement")
                        requiredHint: qsTr("Required")
                        checked: win.agreed
                        onToggled: value => win.agreed = value }
            }

            // 2 Disk Utility
            Column { visible: win.step === 2; anchors.fill: parent; spacing: win.gap
                Flow { width: parent.width; spacing: 8
                    Repeater { model: [
                        ["erase", qsTr("Erase Disk")], ["add", qsTr("Add Partition")],
                        ["delete", qsTr("Delete")], ["resize", qsTr("Resize")],
                        ["merge", qsTr("Merge")] ]
                        PillButton { required property var modelData
                            label: modelData[1]
                            enabled: modelData[0] === "erase"
                                     || modelData[0] === "add"
                                     ? win.diskPath.length > 0
                                     : win.partPath.length > 0
                            onClicked: win.diskOpKind = modelData[0] } }
                    PillButton { label: qsTr("Refresh")
                                 onClicked: { win.diskNotice = ""
                                              Installer.refreshDisks() } }
                }
                Text { visible: win.diskNotice.length > 0
                       width: parent.width; wrapMode: Text.WordWrap
                       color: Theme.danger; font.family: Theme.font
                       font.pixelSize: 14; font.weight: Font.DemiBold
                       text: win.diskNotice }
                GroupCard { width: parent.width
                            height: parent.height - 40 - win.gap
                                    - (win.diskNotice.length > 0 ? 36 : 0)
                            clip: true
                    Flickable { anchors.fill: parent; clip: true
                                contentHeight: diskCol.height + 32
                        Column { id: diskCol; x: win.inset; y: win.gap
                                 width: 740; spacing: 12
                            Repeater { model: Installer.disks
                                Column { id: diskDelegate
                                         required property var modelData
                                         spacing: 8; width: 740
                                    Rectangle { width: 740; height: 96
                                        radius: 16
                                        activeFocusOnTab: modelData.selectable
                                        Accessible.role: Accessible.ListItem
                                        Accessible.name: modelData.identityText
                                        Accessible.selected: win.diskPath === modelData.path
                                        Keys.onSpacePressed: event => { if (modelData.selectable) { win.diskNotice=""; win.diskPath=modelData.path; win.diskLabel=modelData.identityText; win.diskObj=modelData; win.partPath=""; win.partLabel=""; win.partSizeBytes=0 } event.accepted=true }
                                        Keys.onReturnPressed: event => { if (modelData.selectable) { win.diskPath=modelData.path; win.diskLabel=modelData.identityText; win.diskObj=modelData; win.next() } event.accepted=true }
                                        color: win.diskPath === modelData.path
                                               ? Theme.selection
                                               : diskArea.containsMouse
                                                 && modelData.selectable
                                                 ? Theme.capsuleHover
                                                 : Theme.capsule
                                        border.width: win.diskPath === modelData.path ? 2 : 1
                                        border.color: win.diskPath === modelData.path
                                                      ? Theme.accent : Theme.hairline
                                        opacity: !modelData.selectable ? 0.5
                                                 : diskArea.pressed ? 0.8 : 1
                                        Behavior on color { ColorAnimation {
                                            duration: Theme.hoverMs } }
                                        Behavior on border.color {
                                            ColorAnimation {
                                                duration: Theme.hoverMs } }
                                        Behavior on opacity { NumberAnimation {
                                            duration: Theme.pressMs } }
                                        Row { x: win.inset
                                              anchors.verticalCenter: parent.verticalCenter
                                              spacing: 16
                                            Rectangle { width: 48; height: 48
                                                        radius: 12
                                                        color: Theme.grouped
                                                        border.width: 1
                                                        border.color: Theme.hairline
                                                Column { anchors.centerIn: parent
                                                         spacing: 4
                                                    Rectangle { width: 24; height: 15
                                                                radius: 3
                                                                color: "transparent"
                                                                border.width: 2
                                                                border.color: Theme.muted }
                                                    Rectangle { width: 24; height: 3
                                                                radius: 2
                                                                color: Theme.muted } } }
                                            Column { spacing: 3
                                                anchors.verticalCenter: parent.verticalCenter
                                                Text { text: modelData.model
                                                       width: 600
                                                       elide: Text.ElideRight
                                                       color: Theme.text
                                                       font.family: Theme.font
                                                       font.pixelSize: 16
                                                       font.weight: Font.DemiBold }
                                                Text { color: Theme.muted
                                                       width: 600
                                                       elide: Text.ElideRight
                                                       font.family: Theme.font
                                                       font.pixelSize: 12
                                                       text: modelData.sizeText
                                                           + "  ·  " + (modelData.transport
                                                              ? modelData.transport
                                                              : qsTr("Transport unknown"))
                                                           + (modelData.refusal
                                                              ? "  ·  " + modelData.refusal : "") }
                                                Text { color: Theme.muted
                                                       width: 600
                                                       wrapMode: Text.WordWrap
                                                       font.family: Theme.font
                                                       font.pixelSize: 12
                                                       text: modelData.path
                                                           + (modelData.serial
                                                              ? "  ·  " + qsTr("Serial %1").arg(modelData.serial)
                                                              : "") } } }
                                        Rectangle { visible: win.diskPath === modelData.path
                                            anchors.right: parent.right
                                            anchors.rightMargin: win.inset
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: 24; height: 24; radius: 12
                                            color: Theme.accent
                                            Text { anchors.centerIn: parent
                                                   text: "✓"; color: "white"
                                                   font.family: Theme.font
                                                   font.pixelSize: 13
                                                   font.weight: Font.Bold } }
                                        MouseArea { id: diskArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                                            cursorShape: modelData.selectable ? Qt.PointingHandCursor : Qt.ArrowCursor
                                            onClicked: mouse => {
                                                if (!modelData.selectable) { win.diskNotice = modelData.refusal; return }
                                                win.diskNotice = ""; win.diskPath = modelData.path
                                                win.diskLabel = modelData.identityText; win.diskObj = modelData
                                                if (mouse.button === Qt.RightButton) {
                                                    var items = [["erase", qsTr("Erase Disk")], ["add", qsTr("Add Partition")]]
                                                    if (win.partPath.length > 0) items = items.concat([["delete", qsTr("Delete")], ["resize", qsTr("Resize")], ["merge", qsTr("Merge")]])
                                                    win.openCtx(items, diskArea, mouse.x, mouse.y)
                                                } else { win.partPath = ""; win.partLabel = ""; win.partSizeBytes = 0 } }
                                            onDoubleClicked: if (modelData.selectable) win.next() } }
                                    Flow { id: partFlow; visible: modelData.partitions.length > 0
                                          x: 8; width: 724; spacing: 3
                                        Repeater { model: modelData.partitions
                                            Rectangle {
                                                required property var modelData
                                                required property int index
                                                readonly property var palette:
                                                    ["#0a84ff", "#30d5c8", "#bf5af2",
                                                     "#ff9f0a", "#64d2ff", "#30d158"]
                                                activeFocusOnTab: true
                                                Accessible.role: Accessible.ListItem
                                                Accessible.name: modelData.name + " " + modelData.sizeText
                                                Accessible.selected: win.partPath === modelData.path
                                                Keys.onSpacePressed: event => { partArea.selectPart(); event.accepted=true }
                                                width: Math.max(112, Math.min(340,
                                                    44 + Math.log2(Math.max(1,
                                                        modelData.sizeBytes
                                                        / 1073741824)) * 28))
                                                height: 38; radius: 9
                                                color: palette[index % palette.length]
                                                opacity: win.partPath === modelData.path
                                                         || partArea.containsMouse
                                                         ? 1 : 0.72
                                                Behavior on opacity {
                                                    NumberAnimation {
                                                        duration: Theme.hoverMs } }
                                                border.width: win.partPath === modelData.path ? 2 : 0
                                                border.color: "white"
                                                Text { anchors.centerIn: parent
                                                       width: parent.width - 10
                                                       elide: Text.ElideRight
                                                       horizontalAlignment: Text.AlignHCenter
                                                       text: modelData.name + " "
                                                             + modelData.sizeText
                                                       color: "white"
                                                       font.family: Theme.font
                                                       font.pixelSize: 11
                                                       font.weight: Font.DemiBold }
                                                MouseArea { id: partArea
                                                    anchors.fill: parent; hoverEnabled: true
                                                    acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                                                    cursorShape: Qt.PointingHandCursor
                                                    function selectPart() {
                                                        if (!diskDelegate.modelData.selectable) { win.diskNotice = diskDelegate.modelData.refusal; return false }
                                                        win.diskNotice = ""; win.partPath = modelData.path
                                                        win.partLabel = modelData.name; win.partSizeBytes = modelData.sizeBytes
                                                        win.diskPath = diskDelegate.modelData.path
                                                        win.diskLabel = diskDelegate.modelData.identityText
                                                        win.diskObj = diskDelegate.modelData; return true }
                                                    onClicked: mouse => { if (selectPart() && mouse.button === Qt.RightButton)
                                                        win.openCtx([["delete", qsTr("Delete")], ["resize", qsTr("Resize")], ["merge", qsTr("Merge")]], partArea, mouse.x, mouse.y) } } } } }
                                    Repeater { model: modelData.partitions
                                        Text { required property var modelData
                                               x: 8; color: Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: 12
                                               text: modelData.name + "  ·  "
                                                     + modelData.formatText
                                                     + "  ·  " + modelData.sizeText
                                                     + "  ·  " + modelData.path } }
                                    Text { visible: modelData.partitions.length === 0
                                           x: 8; color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: 12
                                           text: qsTr("Existing partitions: none") }
                                } }
                            Text { visible: Installer.disks.length === 0
                                   width: 740; wrapMode: Text.WordWrap
                                   color: Theme.danger; font.family: Theme.font
                                   font.pixelSize: 14
                                   // A failed lsblk read is not
                                   // "no disks" (backend batch59).
                                   text: Installer.disksError.length > 0
                                       ? Installer.disksError
                                       : qsTr("No disks found.") }
                        } } }
            }

            // 3 Account
            Column { visible: win.step === 3; anchors.fill: parent; spacing: win.gap
                Item { width: 1; height: 8 }
                Row { anchors.horizontalCenter: parent.horizontalCenter
                      spacing: 20
                    Rectangle { width: 96; height: 96; radius: 48
                                color: win.avatarColor
                                border.width: 1; border.color: Theme.hairline
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } }
                        Text { anchors.centerIn: parent; color: "white"
                               font.family: Theme.font; font.pixelSize: 38
                               font.weight: Font.Bold
                               text: win.fullName.length > 0
                                     ? win.fullName.charAt(0).toUpperCase()
                                     : "?" } }
                    Column { anchors.verticalCenter: parent.verticalCenter
                             spacing: 10
                        Text { text: qsTr("Account picture")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12; font.weight: Font.DemiBold }
                        Row { spacing: 10
                            Repeater { model: ["#0a84ff", "#bf5af2", "#ff375f",
                                               "#ff9f0a", "#30d158", "#64d2ff"]
                                Rectangle { required property string modelData
                                    width: 32; height: 32; radius: 16
                                    activeFocusOnTab: true
                                    Accessible.role: Accessible.RadioButton
                                    Accessible.name: qsTr("Account picture colour %1").arg(modelData)
                                    Accessible.checked: win.avatarColor === modelData
                                    Keys.onSpacePressed: event => { win.avatarColor=modelData; event.accepted=true }
                                    Keys.onReturnPressed: event => { win.avatarColor=modelData; event.accepted=true }
                                    color: modelData
                                    border.width: win.avatarColor === modelData ? 3 : 1
                                    border.color: "white"
                                    scale: swatchArea.pressed
                                           && !Theme.reduceMotion
                                           ? 0.9
                                           : swatchArea.containsMouse
                                             && !Theme.reduceMotion ? 1.12 : 1
                                    Behavior on scale { NumberAnimation {
                                        duration: Theme.springMs
                                        easing.type: Easing.OutCubic } }
                                    Behavior on border.width {
                                        NumberAnimation {
                                            duration: Theme.hoverMs } }
                                    MouseArea { id: swatchArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.avatarColor = modelData } } } } } }
                GroupCard { width: parent.width; height: win.rowH * 5
                    Column { anchors.fill: parent
                        FieldRow { id: fullNameField; width: parent.width
                            label: qsTr("Full name")
                            placeholder: qsTr("Your name"); text: win.fullName
                            onEdited: { win.fullName = text
                                        win.suggestUsername() } }
                        Rectangle { x: win.inset
                                    width: parent.width - win.inset; height: 1
                                    color: Theme.separator }
                        FieldRow { width: parent.width
                            label: qsTr("Account name"); placeholder: qsTr("account name")
                            text: win.username
                            onEdited: win.username = text }
                        Rectangle { x: win.inset
                                    width: parent.width - win.inset; height: 1
                                    color: Theme.separator }
                        FieldRow { width: parent.width; secret: true
                            label: qsTr("Password")
                            onEdited: win.password = text }
                        Rectangle { x: win.inset
                                    width: parent.width - win.inset; height: 1
                                    color: Theme.separator }
                        FieldRow { width: parent.width; secret: true
                            label: qsTr("Verify password")
                            onEdited: win.password2 = text }
                        Rectangle { x: win.inset
                                    width: parent.width - win.inset; height: 1
                                    color: Theme.separator }
                        FieldRow { width: parent.width
                            label: qsTr("Password hint")
                            placeholder: qsTr("Optional")
                            onEdited: win.hint = text } } }
                Row { spacing: 6
                    Repeater { model: 3
                        Rectangle { required property int index
                            width: 112; height: 6; radius: 3
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                            color: index < win.strength
                                   ? (win.strength === 1 ? Theme.danger
                                      : win.strength === 2 ? "#ff9f0a"
                                      : "#30d158")
                                   : Theme.off } }
                    Text { color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 12
                           anchors.verticalCenter: parent.verticalCenter
                           text: win.strength === 0 ? ""
                                 : win.strength === 1 ? qsTr("Weak")
                                 : win.strength === 2 ? qsTr("Good")
                                 : qsTr("Strong") } }
                Text { visible: win.username.length > 0
                                && !Installer.validUsername(win.username)
                       color: Theme.danger; font.family: Theme.font
                       font.pixelSize: 12
                       text: qsTr("Account name: lowercase letters, numbers, - and _ only.") }
                Text { visible: win.password.length > 0
                                && win.password.length < 8
                       color: Theme.danger; font.family: Theme.font
                       font.pixelSize: 12
                       text: qsTr("Password must be at least 8 characters.") }
                Text { visible: win.password2.length > 0
                                && win.password !== win.password2
                       color: Theme.danger; font.family: Theme.font
                       font.pixelSize: 12
                       text: qsTr("Passwords do not match.") }
                Text { visible: win.username.length > 0
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 12
                       text: qsTr("You will sign in as \u201c%1\u201d \u2014 remember this exact account name.")
                                 .arg(win.username) }
                Text { visible: Installer.passwordLayoutSensitive(win.password)
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 12
                       text: qsTr("Your password has symbols that sit on different keys on some keyboards. Use Show to check it, and pick your real keyboard in the next step.") }
            }

            // 4 Region
            Column { visible: win.step === 4; anchors.fill: parent; spacing: win.gap
                SearchField { id: tzSearch; width: parent.width
                    placeholder: qsTr("Search time zones…")
                    accessibleName: qsTr("Search time zones")
                    onTextChanged: { win.tzQuery = text
                                     tzList.currentIndex =
                                         tzList.count > 0 ? 0 : -1 }
                    onMoveRequested: delta => {
                        if (tzList.count > 0) {
                            tzList.currentIndex = Math.max(0, Math.min(
                                tzList.count - 1,
                                (tzList.currentIndex < 0 ? 0
                                     : tzList.currentIndex) + delta))
                            tzList.positionViewAtIndex(
                                tzList.currentIndex, ListView.Contain)
                            tzList.forceActiveFocus()
                        }
                    }
                    onConfirmRequested: {
                        win.selectCurrentZone()
                        continueButton.forceActiveFocus()
                    } }
                GroupCard { width: parent.width; clip: true
                            // stage minus search, label, chips, footer line
                            height: parent.height - 44 - 20 - 88 - 18
                                    - win.gap * 4
                    ListView { id: tzList; anchors.fill: parent; clip: true
                        model: win.filteredZones
                        activeFocusOnTab: true
                        Accessible.role: Accessible.List
                        Accessible.name: qsTr("Time zones")
                        Keys.onSpacePressed: win.selectCurrentZone()
                        Keys.onReturnPressed: {
                            win.selectCurrentZone()
                            continueButton.forceActiveFocus()
                        }
                        Keys.onEnterPressed: {
                            win.selectCurrentZone()
                            continueButton.forceActiveFocus()
                        }
                        keyNavigationEnabled: true
                        onModelChanged: Qt.callLater(win.syncTz)
                        delegate: Rectangle {
                            required property string modelData
                            required property int index
                            width: tzList.width; height: 48
                            Accessible.role: Accessible.ListItem
                            Accessible.name:
                                modelData.split("_").join(" ")
                            Accessible.selected:
                                win.timezone === modelData
                            Accessible.onPressAction: {
                                win.timezone = modelData
                                tzList.currentIndex = index
                            }
                            color: win.timezone === modelData
                                   ? Theme.selection
                                   : (tzArea.containsMouse ? Theme.hover
                                                           : "transparent")
                            border.width: ListView.isCurrentItem
                                          && tzList.activeFocus ? 2 : 0
                            border.color: Theme.accent
                            opacity: tzArea.pressed ? 0.75 : 1
                            Behavior on color { ColorAnimation {
                                duration: Theme.hoverMs } }
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.pressMs } }
                            Text { x: win.inset
                                   width: parent.width - win.inset * 2 - 40
                                   elide: Text.ElideRight
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: modelData.split("_").join(" ")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: 15 }
                            Text { visible: win.timezone === modelData
                                   anchors.right: parent.right
                                   anchors.rightMargin: win.inset
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: "✓"; color: Theme.accent
                                   font.family: Theme.font
                                   font.pixelSize: 17; font.weight: Font.Bold }
                            MouseArea { id: tzArea; anchors.fill: parent
                                        hoverEnabled: true
                                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            win.timezone = modelData
                                            tzList.currentIndex = index
                                        }
                                        onDoubleClicked: {
                                            win.timezone = modelData
                                            tzList.currentIndex = index
                                            win.next()
                                        } } } }
                    Text { anchors.centerIn: parent
                           width: parent.width - win.inset * 2
                           horizontalAlignment: Text.AlignHCenter
                           wrapMode: Text.WordWrap
                           elide: Text.ElideRight
                           maximumLineCount: 3
                           visible: tzList.count === 0
                           text: qsTr("No time zone matches “%1”").arg(win.tzQuery)
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 15 } }
                Text { text: qsTr("Keyboard"); color: Theme.text
                       font.family: Theme.font; font.pixelSize: 16
                       font.weight: Font.DemiBold }
                Flow { width: parent.width; spacing: 8
                    Repeater { model: Installer.keyboards
                        Rectangle { required property string modelData
                            width: kbText.implicitWidth + 32; height: 40
                            activeFocusOnTab: true
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: modelData
                            Accessible.checked: win.keyboard === modelData
                            Keys.onSpacePressed: event => { win.keyboard=modelData; event.accepted=true }
                            Keys.onReturnPressed: event => { win.keyboard=modelData; event.accepted=true }
                            radius: 20
                            color: win.keyboard === modelData ? Theme.accent
                                   : kbArea.containsMouse
                                     ? Theme.capsuleHover : Theme.capsule
                            border.width: 1
                            border.color: win.keyboard === modelData
                                          ? "transparent" : Theme.hairline
                            scale: kbArea.pressed && !Theme.reduceMotion
                                   ? Theme.pressScale : 1
                            Behavior on color { ColorAnimation {
                                duration: Theme.hoverMs } }
                            Behavior on scale { NumberAnimation {
                                duration: Theme.pressMs
                                easing.type: Easing.OutCubic } }
                            Text { id: kbText; anchors.centerIn: parent
                                   text: modelData
                                   color: win.keyboard === modelData
                                          ? "white" : Theme.text
                                   font.family: Theme.font; font.pixelSize: 13
                                   font.weight: Font.DemiBold }
                            MouseArea { id: kbArea; anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.keyboard = modelData } } } }
                Text { text: qsTr("Language: %1").arg(win.languageLabel)
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 13 }
                Text { visible: win.keyboard !== "English (US)"
                                && win.keyboard !== "English (India)"
                                && Installer.passwordLayoutSensitive(win.password)
                       color: Theme.danger; font.family: Theme.font
                       font.pixelSize: 12; wrapMode: Text.WordWrap
                       width: parent.width
                       text: qsTr("Your password contains symbols that are on different keys on a %1 keyboard. The login screen will use this keyboard, so type the password the way it will be typed there.").arg(win.keyboard) }
            }

            // 5 Summary
            Column { visible: win.step === 5; anchors.fill: parent; spacing: 10
                GroupCard { width: parent.width; height: win.rowH * 4
                    Column { anchors.fill: parent
                        Repeater { model: [
                            [qsTr("Disk"), win.diskLabel],
                            [qsTr("Sign in as"), win.username + "  \u00b7  " + win.fullName],
                            [qsTr("Language"), win.languageLabel + " · " + win.keyboard],
                            [qsTr("Time zone"), win.timezone] ]
                            Item { required property var modelData
                                   required property int index
                                   width: win.contentW; height: win.rowH
                                Text { x: win.inset; width: win.labelW
                                       anchors.verticalCenter: parent.verticalCenter
                                       text: modelData[0]; color: Theme.muted
                                       elide: Text.ElideRight
                                       font.family: Theme.font
                                       font.pixelSize: 14 }
                                Text { x: win.fieldX
                                       width: win.contentW - win.fieldX
                                              - win.inset
                                       elide: Text.ElideRight
                                       anchors.verticalCenter: parent.verticalCenter
                                       text: modelData[1]; color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: 14
                                       font.weight: Font.DemiBold }
                                Rectangle { visible: index < 3
                                            anchors.bottom: parent.bottom
                                            x: win.inset
                                            width: win.contentW - win.inset
                                            height: 1
                                            color: Theme.separator } } } } }
                // Exact target + what is on it now, wrapped in
                // full — the Disk row above elides, this never does.
                Column { spacing: 4; x: win.inset
                         visible: win.diskObj !== null
                    Text { width: win.contentW - win.inset
                           wrapMode: Text.WordWrap; lineHeight: 1.35
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: 13; font.weight: Font.DemiBold
                           text: win.diskObj ? win.diskObj.identityText : "" }
                    Text { width: win.contentW - win.inset
                           wrapMode: Text.WordWrap; lineHeight: 1.35
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 13
                           text: win.diskObj ? win.diskObj.contentsText : "" } }
                Column { spacing: 4; x: win.inset
                    Repeater { model: Installer.planFor(win.diskLabel,
                                                        win.username)
                        Row { required property string modelData; spacing: 12
                            Text { text: "•"; color: Theme.accent
                                   font.family: Theme.font
                                   width: 12
                                   horizontalAlignment: Text.AlignHCenter
                                   font.pixelSize: 14 }
                            Text { text: modelData; color: Theme.muted
                                   width: 716; wrapMode: Text.WordWrap
                                   lineHeight: 1.35
                                   font.family: Theme.font
                                   font.pixelSize: 13 } } } }
                Text { x: win.inset; width: win.contentW - win.inset
                       wrapMode: Text.WordWrap; lineHeight: 1.35
                       color: Theme.danger; font.family: Theme.font
                       font.pixelSize: 14; font.weight: Font.DemiBold
                       text: qsTr("⚠ Everything on %1 will be deleted.")
                             .arg(win.diskLabel) }
            }

            // 6 Installing
            property real spinAngle // 0 by default; an initialiser
            // binding + NumberAnimation value source cannot combine
            NumberAnimation on spinAngle {
                running: win.step === 6 && Installer.running
                         && !Theme.reduceMotion
                from: 0; to: 360; duration: 1200
                loops: Animation.Infinite }
            Column { visible: win.step === 6; anchors.fill: parent; spacing: win.gap
                Item { width: 1; height: 8 }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                       text: Installer.percent + "%"
                       color: Theme.text; font.family: Theme.font
                       // No font.features tnum: Qt 6.7+ only,
                       // fails whole component load on Qt 6.4.
                       font.pixelSize: 72; font.weight: Font.Bold }
                Rectangle { width: 640; height: 8; radius: 4; color: Theme.off
                            anchors.horizontalCenter: parent.horizontalCenter
                    Rectangle { height: parent.height; radius: 4
                                width: parent.width * Installer.progress
                                color: Installer.failed ? Theme.danger
                                                        : Theme.accent
                                Behavior on width { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0
                                              : Theme.springMs
                                    easing.type: Easing.OutCubic } }
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } } } }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 14
                       text: Installer.statusText
                             + (Installer.remainingText
                                ? "  ·  " + Installer.remainingText : "") }
                // ONE checklist read top-to-bottom, then the
                // second column continues it (column-major).
                // The old Grid columns:2 filled row-major,
                // interleaving the single phase list into what
                // read as two mismatched checklists side by
                // side (Pratik, Dec 21 19:50 photo).
                Row { anchors.horizontalCenter: parent.horizontalCenter
                      spacing: 32; visible: !win.showLog
                    Repeater { model: 2
                        Column { required property int index
                                 spacing: 6
                            readonly property int col: index
                            readonly property int perCol: Math.ceil(
                                Installer.stepLabels.length / 2)
                            Repeater {
                                model: Installer.stepLabels.slice(
                                    col * perCol, (col + 1) * perCol)
                                Row { required property string modelData
                                      required property int index
                                      spacing: 10; width: 348
                                      readonly property int phase:
                                          col * perCol + index
                                    Text { width: 20
                                           horizontalAlignment: Text.AlignHCenter
                                           color: phase < Installer.phaseIndex
                                                  ? Theme.accent : Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: 13
                                           Behavior on color { ColorAnimation {
                                               duration: Theme.fadeMs } }
                                           rotation: phase === Installer.phaseIndex
                                                     && Installer.running
                                                     && !Theme.reduceMotion
                                                     ? stage.spinAngle : 0
                                           text: phase < Installer.phaseIndex ? "✓"
                                                 : phase === Installer.phaseIndex
                                                   && Installer.running ? "◐" : "○" }
                                    Text { text: modelData; font.family: Theme.font
                                           width: 318; elide: Text.ElideRight
                                           font.pixelSize: 13
                                           color: phase === Installer.phaseIndex
                                                  ? Theme.text : Theme.muted
                                           font.weight: phase === Installer.phaseIndex
                                                        ? Font.DemiBold : Font.Normal } } } } } }
                Row { anchors.horizontalCenter: parent.horizontalCenter
                      spacing: 10
                    PillButton { id: logBtn; label: win.showLog ? qsTr("Hide log")
                                                    : qsTr("Show log")
                                 onClicked: win.showLog = !win.showLog }
                    PillButton { visible: Installer.failed
                                 label: qsTr("Back to summary")
                                 onClicked: win.step = 5 } }
                GroupCard { visible: win.showLog; width: parent.width
                            height: 176; clip: true
                    Flickable { id: logFlick; anchors.fill: parent
                                anchors.margins: win.inset
                                contentHeight: logText.height; clip: true
                                property bool followTail: true
                                onMovementEnded: followTail = contentY >= contentHeight - height - 24
                                onContentYChanged: if (!moving) followTail = contentY >= contentHeight - height - 24
                                // Always follow the newest line:
                                // on failure the real error is at
                                // the END of the log, and the view
                                // used to stay parked at the top
                                // (Pratik, Dec 20).
                                function scrollToEnd() {
                                    contentY = Math.max(0,
                                        contentHeight - height)
                                }
                                onContentHeightChanged: if (followTail) scrollToEnd()
                                onVisibleChanged: if (visible)
                                    Qt.callLater(scrollToEnd)
                        TextEdit { id: logText; width: 740
                               readOnly: true; selectByMouse: true
                               Accessible.role: Accessible.EditableText
                               Accessible.name: qsTr("Installation log")
                               text: Installer.logText; color: Theme.muted
                               font.family: Theme.monoFont; font.pixelSize: 11
                               wrapMode: Text.WrapAnywhere } } }
            }

            // 7 Done
            Column { visible: win.step === 7; anchors.fill: parent; spacing: win.gap
                Item { width: 1; height: 72 }
                Item { width: 96; height: 96
                       anchors.horizontalCenter: parent.horizontalCenter
                Rectangle { anchors.fill: parent; radius: 48
                            color: "#30d158"
                            scale: win.step === 7 ? 1 : 0.8
                            opacity: win.step === 7 ? 1 : 0
                            Behavior on scale { NumberAnimation {
                                duration: Theme.reduceMotion ? 0
                                          : Theme.springMs + 80
                                easing.type: Easing.OutCubic } }
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.fadeMs } }
                    Text { anchors.centerIn: parent; text: "✓"; color: "white"
                           font.family: Theme.font
                           font.pixelSize: 44; font.weight: Font.Bold } } }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                       width: 620; horizontalAlignment: Text.AlignHCenter
                       wrapMode: Text.WordWrap
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 15; lineHeight: 1.35
                       text: qsTr("Sign in as \u201c%1\u201d with the password you created. Welcome to Vision.").arg(win.username) }
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 620
                    height: mediaText.implicitHeight + 28
                    radius: 12
                    color: Qt.rgba(1, 0.62, 0.04, 0.16)
                    Text {
                        id: mediaText
                        anchors.fill: parent; anchors.margins: 14
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: 15; lineHeight: 1.35
                        text: win.restartWarned
                            ? qsTr("The installation media is still attached. If you restart now, this installer may open again instead of your new Vision. Disconnect the media first, then restart.")
                            : qsTr("Remove or disconnect the installation media before restarting, so your computer starts your new Vision — not this installer again.")
                    }
                }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                       width: 620; horizontalAlignment: Text.AlignHCenter
                       wrapMode: Text.WordWrap
                       visible: Installer.restartError.length > 0
                       color: "#ff453a"; font.family: Theme.font
                       font.pixelSize: 15
                       text: Installer.restartError }
                PillButton { id: restartBtn; anchors.horizontalCenter: parent.horizontalCenter
                             label: win.restartWarned
                                    ? qsTr("Restart Anyway")
                                    : qsTr("Restart")
                             primary: true
                             onClicked: {
                                 if (Installer.liveMediumPresent
                                         && !win.restartWarned)
                                     win.restartWarned = true
                                 else
                                     Installer.restartNow()
                             } }
            }
        }
        PillButton { id: backBtn; anchors.bottom: parent.bottom; anchors.left: parent.left
                     anchors.bottomMargin: 28
                     anchors.leftMargin: (card.width - win.contentW) / 2
                     label: qsTr("Back")
                     visible: win.step > 0 && win.step < 6
                     onClicked: win.back() }
        PillButton { id: continueButton
                     anchors.bottom: parent.bottom; anchors.right: parent.right
                     anchors.bottomMargin: 28
                     anchors.rightMargin: (card.width - win.contentW) / 2
                     primary: true
                     danger: win.step === 5
                     visible: win.step < 6; enabled: win.canContinue
                     label: win.step === 1 ? qsTr("Agree and Continue")
                            : win.step === 5 ? qsTr("Erase and Install")
                              : qsTr("Continue")
                     onClicked: win.next() }
    }

    // Disk/partition context menu: only applicable verbs (F9).
    Rectangle { id: ctxMenu; visible: win.ctxItems.length > 0; z: 50
        x: win.ctxX; y: win.ctxY; width: 208; height: ctxCol.height + 12; radius: 12
        color: Theme.dark ? "#2c2c2e" : "#ffffff"; border.width: 1; border.color: Theme.hairline
        Accessible.role: Accessible.PopupMenu; Accessible.name: qsTr("Disk actions")
        Column { id: ctxCol; x: 6; y: 6; width: 196
            Repeater { model: win.ctxItems
                Rectangle { required property var modelData; width: 196; height: 36; radius: 8
                    color: ctxArea.containsMouse ? Theme.hover : "transparent"
                    activeFocusOnTab: true
                    Accessible.role: Accessible.MenuItem; Accessible.name: modelData[1]
                    Keys.onReturnPressed: event => { win.diskOpKind = modelData[0]; win.ctxItems = []; event.accepted = true }
                    Text { x: 12; anchors.verticalCenter: parent.verticalCenter; text: modelData[1]
                           color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
                    MouseArea { id: ctxArea; anchors.fill: parent; hoverEnabled: true
                                onClicked: { win.diskOpKind = modelData[0]; win.ctxItems = [] } } } } } }
    // ---- Disk Utility operation sheet ----
    Rectangle {
        anchors.fill: parent
        visible: opacity > 0
        opacity: win.diskOpKind !== "" ? 1 : 0
        Behavior on opacity { NumberAnimation {
            duration: win.diskOpKind !== "" ? Theme.backdropMs
                                            : Theme.dialogOutMs
            easing.type: Easing.OutCubic } }
        color: Qt.rgba(0, 0, 0, 0.45)
        MouseArea { anchors.fill: parent; onClicked: if (win.sheetKind === "add" || win.sheetKind === "resize") win.diskOpKind = "" }
        Rectangle {
            anchors.centerIn: parent; width: 544; radius: 24
            height: sheetCol.height + 56
            scale: win.diskOpKind !== "" || Theme.reduceMotion
                   ? 1 : Theme.dialogScaleFrom
            opacity: win.diskOpKind !== "" ? 1 : 0
            transform: Translate {
                y: win.diskOpKind !== "" || Theme.reduceMotion ? 0 : 12
                Behavior on y { NumberAnimation {
                    duration: win.diskOpKind !== "" ? Theme.dialogInMs
                                                    : Theme.dialogOutMs
                    easing.type: Easing.OutCubic } } }
            Behavior on scale { NumberAnimation {
                duration: win.diskOpKind !== "" ? Theme.dialogInMs
                                                : Theme.dialogOutMs
                easing.type: Easing.OutCubic } }
            Behavior on opacity { NumberAnimation {
                duration: win.diskOpKind !== "" ? Theme.dialogInMs
                                                : Theme.dialogOutMs
                easing.type: Easing.OutCubic } }
            // Opaque flat sheet, not glassStrong translucent glass.
            color: Theme.dark ? "#2c2c2e" : "#ffffff"; border.width: 1
            border.color: Theme.hairline
            MouseArea { anchors.fill: parent }
            Column { id: sheetCol; x: 32; y: 28; width: 480; spacing: 16
                Text { color: Theme.text; font.family: Theme.font
                       font.pixelSize: 24; font.weight: Font.Bold
                       text: win.sheetKind === "erase" ? qsTr("Erase Disk")
                             : win.sheetKind === "add" ? qsTr("Add Partition")
                             : win.sheetKind === "delete" ? qsTr("Delete Partition")
                             : win.sheetKind === "resize" ? qsTr("Resize Partition")
                             : qsTr("Merge Partition") }
                Text { width: 480; wrapMode: Text.WordWrap; color: Theme.muted
                       font.family: Theme.font; font.pixelSize: 14
                       lineHeight: 1.35
                       text: win.sheetKind === "erase"
                             ? qsTr("All data on %1 will be deleted.").arg(win.diskLabel)
                             : win.sheetKind === "add"
                             ? qsTr("Creates a new partition in free space on %1.").arg(win.diskLabel)
                             : win.sheetKind === "delete"
                             ? qsTr("Deletes “%1”. Its data will be lost.").arg(win.partLabel)
                             : win.sheetKind === "resize"
                             ? qsTr("Resizes “%1”. Shrinking below the space in use can delete data.").arg(win.partLabel)
                             : qsTr("Deletes “%1” and grows the previous partition into its space. Data on it will be lost.").arg(win.partLabel) }
                // Exact disk + existing contents at the
                // irreversible click; no typed confirmation
                // (Pratik, Dec 20).
                Column { visible: win.diskObj !== null; spacing: 4
                    Text { width: 480; wrapMode: Text.WordWrap
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: 13; font.weight: Font.DemiBold
                           lineHeight: 1.35
                           text: win.diskObj ? win.diskObj.identityText : "" }
                    Text { width: 480; wrapMode: Text.WordWrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 13; lineHeight: 1.35
                           text: win.diskObj ? win.diskObj.contentsText : "" } }
                Column { visible: win.sheetKind === "add"
                                  || win.sheetKind === "resize"; spacing: 7
                    Text { color: Theme.text; font.family: Theme.font
                           font.pixelSize: 14
                           text: qsTr("Size: %1 GiB").arg(Math.round(win.opSize)) }
                    GlassSlider { width: 480; from: 1; to: win.maxOpGiB
                                  step: 1; suffix: qsTr(" GiB")
                                  label: qsTr("Size")
                                  value: Math.min(win.opSize, win.maxOpGiB)
                                  Accessible.role: Accessible.Slider
                                  Accessible.name: qsTr("Size in GiB")
                                  onMoved: value => win.opSize = value } }
                GroupCard { visible: win.sheetKind === "add"
                            width: 480; height: win.rowH
                    FieldRow { width: parent.width; label: qsTr("Name")
                               text: win.opName
                               onEdited: win.opName = text } }
                Row { spacing: 12
                    PillButton { id: sheetCancel; label: qsTr("Cancel")
                                 onClicked: win.diskOpKind = "" }
                    PillButton { label: qsTr("Apply")
                        primary: true; danger: true
                        enabled: win.sheetApplyEnabled
                        onClicked: {
                            Installer.diskOp(win.diskOpKind, win.diskPath,
                                win.partPath, win.opSize, win.opName)
                            win.diskOpKind = "" } } }
            }
        }
    }
}
