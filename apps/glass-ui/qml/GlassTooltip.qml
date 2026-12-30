import QtQuick
import QtQuick.Window
// Shared toolbar tooltip (video-study 29 P1: icon-only controls
// had labels for Accessible only, nothing on hover). macOS help
// tag grammar (pattern studied in rask-project/rask HelpTag, MIT):
// plain rounded tag, NO tail/beak, 11px label, +16/+8 padding,
// shown after Theme.tooltipDelayMs of steady hover, static (no
// glide -- glide is Dock grammar, toolbar tooltips just appear).
// Usage: GlassTooltip { text: "Search"; shown: area.containsMouse }
// Batch1082 (Testing1079 F1-F10): the pill is a WINDOW overlay
// (reparented to the window contentItem, like GlassPopupButton's
// menu), clamped inside the window and flipped to the other side
// of the anchor when the preferred side has no room -- a later
// sibling or clipping ancestor can no longer paint over / cut it,
// and edge anchors keep the whole tag on screen. Pressing the
// anchor dismisses it until re-hover; keyboard focus on the
// anchor shows it too. One global delay (Theme.tooltipDelayMs),
// no per-instance option ("jo hai wahi kro").
Item {
    id: root
    property string text: ""
    property bool shown: false
    property bool above: true // preferred side; flips if no room
    readonly property bool tipVisible: root._visible
    // Foreign text (tray tooltips) may carry markup/newlines:
    // display is one normalized plain-text paragraph (F1/F8).
    readonly property string _displayText:
        root.text.replace(/\s+/g, " ").trim()
    readonly property bool _focusShown: root.parent !== null
        && root.parent.activeFocus && Theme.keyboardNavigation
    readonly property bool _trigger: root.shown || root._focusShown
    readonly property bool _wanted: root._trigger
        && root._displayText.length > 0 && root._live
        && !root._suppressed && !root._deactivated
    property bool _visible: false
    property bool _suppressed: false
    property bool _live: true
    property bool _deactivated: false
    property bool _wasActive: false
    property int _geom: 0
    property var _watched: []

    function _arm() {
        var delay = Math.max(0, Theme.tooltipDelayMs)
        if (root._wanted) {
            root._ensureOverlay()
            if (delay === 0) root._visible = true
            else delayTimer.restart()
        } else {
            delayTimer.stop()
            root._visible = false
        }
    }
    on_WantedChanged: root._arm()
    on_TriggerChanged: if (!root._trigger) root._suppressed = false
    Timer {
        id: delayTimer
        interval: Math.max(0, Theme.tooltipDelayMs)
        onTriggered: if (root._wanted) root._visible = true
    }
    // A handler on this full-size overlay can take the press away
    // from the MouseArea beneath it. Observe the owner's state only.
    property bool anchorPressed: false
    onAnchorPressedChanged: if (anchorPressed) root._suppressed = true
    // Ancestor liveness + geometry (F2/F7): visible does not
    // propagate, so walk the chain like GlassIconButton._live.
    function _computeLive() {
        var it = root
        while (it) {
            if (!it.visible || !it.enabled) return false
            it = it.parent
        }
        return true
    }
    function _refresh() {
        root._live = root._computeLive()
        root._geom++
    }
    function _disconnectWatchers() {
        for (var n = 0; n < root._watched.length; n++) {
            var w = root._watched[n]
            if (!w) continue
            w.visibleChanged.disconnect(root._refresh)
            w.enabledChanged.disconnect(root._refresh)
            w.xChanged.disconnect(root._refresh)
            w.yChanged.disconnect(root._refresh)
            w.widthChanged.disconnect(root._refresh)
            w.heightChanged.disconnect(root._refresh)
        }
        root._watched = []
    }
    function _rewire() {
        root._disconnectWatchers()
        var it = root
        while (it) {
            it.visibleChanged.connect(root._refresh)
            it.enabledChanged.connect(root._refresh)
            it.xChanged.connect(root._refresh)
            it.yChanged.connect(root._refresh)
            it.widthChanged.connect(root._refresh)
            it.heightChanged.connect(root._refresh)
            root._watched.push(it)
            it = it.parent
        }
        root._refresh()
    }
    onParentChanged: root._rewire()
    Component.onCompleted: root._rewire()
    Component.onDestruction: {
        root._disconnectWatchers()
        // The declarative child is owned by root even after visual
        // reparenting. Only dynamically created objects allow destroy().
        if (pill) pill.parent = root
    }
    // Window resigning active hides the tag (F7); a panel window
    // that was never active (menu bar) is not latched off.
    Connections {
        target: root.Window.window
        function onActiveChanged() {
            var win = root.Window.window
            if (!win) return
            if (win.active) {
                root._wasActive = true
                root._deactivated = false
            } else if (root._wasActive) {
                root._deactivated = true
            }
        }
    }
    function _ensureOverlay() {
        var win = root.Window.window
        var overlay = win ? win.contentItem : null
        if (overlay && pill.parent !== overlay) pill.parent = overlay
    }
    // Placement in overlay (window) coordinates (F2): centred on
    // the anchor, clamped to a 6px window margin, flipped when
    // the preferred side cannot fit the pill.
    function _pos() {
        var geom = root._geom // ancestor-move dependency
        var win = root.Window.window
        var overlay = win ? win.contentItem : null
        var winW = overlay ? overlay.width : root.width
        var winH = overlay ? overlay.height : root.height
        var ax = 0, ay = 0, aw = root.width, ah = root.height
        if (root.parent && overlay) {
            var p = root.parent.mapToItem(overlay, 0, 0)
            ax = p.x; ay = p.y
            aw = root.parent.width; ah = root.parent.height
        }
        var pw = pill.width, ph = pill.height
        var margin = 6, gap = Theme.tooltipGap
        var cx = ax + aw / 2
        var x = Math.max(margin, Math.min(cx - pw / 2,
                                          winW - pw - margin))
        var yAbove = ay - gap - ph
        var yBelow = ay + ah + gap
        var y
        if (root.above) {
            y = yAbove >= margin ? yAbove
                : (yBelow + ph <= winH - margin ? yBelow
                   : Math.max(margin,
                              Math.min(yAbove, winH - ph - margin)))
        } else {
            y = yBelow + ph <= winH - margin ? yBelow
                : (yAbove >= margin ? yAbove
                   : Math.max(margin,
                              Math.min(yBelow, winH - ph - margin)))
        }
        return { "x": x, "y": y }
    }

    anchors.fill: parent
    z: 30000
    Accessible.role: Accessible.ToolTip
    Accessible.name: root._displayText
    Accessible.ignored: root._displayText.length === 0

    // No tooltip shadow (Pratik Dec 24): hairline pill only.
    // Material (F6): frosted near-opaque tooltipGlass on the
    // shared GlassPanel rim/sheen -- text surface, never ghosting
    // over a bright wallpaper patch; Clear stays for chrome.
    GlassPanel {
        id: pill
        objectName: "glassTooltipPill"
        parent: root
        x: root._pos().x
        y: root._pos().y
        z: 30000
        width: label.width + 16
        height: Math.max(Theme.tooltipH, label.implicitHeight + 8)
        radius: Theme.radiusChip
        color: Theme.tooltipGlass
        border.color: Theme.hairline
        border.width: Theme.hairlineWidth
        visible: root._visible || pill.opacity > 0.01
        opacity: root._visible ? 1 : 0
        Behavior on opacity {
            NumberAnimation {
                duration: Theme.reduceMotion
                          ? Theme.reduceMotionFadeMs : 60
            }
        }
        // batch866: tooltip text can be app-controlled
        // (tray item Title in the menu bar) -- PlainText,
        // never AutoText markup/img fetch on hover.
        Text {
            textFormat: Text.PlainText
            id: label
            objectName: "glassTooltipLabel"
            anchors.centerIn: parent
            text: root._displayText
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.subhead
            wrapMode: Text.WordWrap
            maximumLineCount: 3
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            width: Math.min(implicitWidth, Theme.tooltipMaxW,
                Math.max(0, (root.Window.window ? root.Window.window.width
                                                : Theme.tooltipMaxW + 28) - 28))
        }
    }
}
