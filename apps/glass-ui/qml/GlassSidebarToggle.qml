import QtQuick
import GlassUI
// THE hide/show sidebar button (Pratik Dec 23: the old icon was
// ugly everywhere and every app hand-rolled its own). One shared
// component: mac sidebar.left glyph (assets sidebar.svg), quiet
// at rest (no selected slab - the mac frames f-0232/f-1486 show
// no toggle at all), hover pill, pressed fill + scale, tooltip
// naming the ACTION + shortcut (batch1052, Testing1049 F1-F10).
// Usage: GlassSidebarToggle { sidebarOpen: win.sidebarOpen
//                              onToggled: win.sidebarOpen = !win.sidebarOpen }
// Wrap in GlassGroup when it stands alone in a toolbar; drop it
// bare into an existing group otherwise. Do not set onClicked
// (it would replace the internal handler) - use onToggled.
// Callers with a specific sidebar (Calendar/Calculator) override
// toolTip only; the AT name follows that same text. State is
// cued on the control itself: filled glyph when open, bold when
// closed, Accessible.description naming the state (the name
// stays the action, never "Hide Sidebar, checked").
// Persistence is central: Prefs remembers open/closed per app
// (applicationName) and restores it on launch by emitting
// toggled once, so every caller gains mac per-app sidebar
// memory with no per-app wiring; apps that already persist
// (Calculator/Reminders/Text) agree with the stored value and
// never double-flip. Ctrl+Meta+S (mac Ctrl+Cmd+S) toggles from
// anywhere in the window; Reminders' Ctrl+Alt+S also stays.
GlassIconButton {
    id: root
    property bool sidebarOpen: true
    property bool _ready: false
    readonly property string actionLabel: root.sidebarOpen
        ? qsTr("Hide Sidebar") : qsTr("Show Sidebar")
    signal toggled()
    icon: "sidebar"
    // 18, not 17: the sidebar glyph's ink is wider than tall
    // (12.4x10 in its 16 box), so 17 reads small next to round
    // toolbar glyphs; 18 matches their optical weight.
    glyphSize: 18
    glyphWeight: root.sidebarOpen ? "fill" : "bold"
    label: root.actionLabel
    selected: false
    // F4/F6/F7/F8 grammar via base opt-ins.
    tipReshowOnActivate: true
    mouseStealsFocus: false
    escapeFocusNext: true
    horizontalArrowToggle: true
    swallowSecondary: true
    LayoutMirroring.enabled: Qt.application.layoutDirection
                             === Qt.RightToLeft
    Accessible.checkable: false
    Accessible.name: root.toolTip.length > 0 ? root.toolTip
                                              : root.actionLabel
    Accessible.description: root.sidebarOpen
        ? qsTr("Sidebar is shown") : qsTr("Sidebar is hidden")
    // Tooltip = caller text (or action) + shortcut, never empty.
    toolTip: root.actionLabel
    toolTipSuffix: "  Ctrl+⌘S"
    onHorizontalArrow: expand => {
        if (expand !== root.sidebarOpen) root.toggled()
        else root._moveFocus(expand ? 1 : -1)
    }
    onSidebarOpenChanged: if (root._ready)
                              Prefs.setSidebarState(root.sidebarOpen)
    // F5: invariants are enforced, not comment-only. A caller
    // override of icon/selected/glyphSize is put back; label
    // and toolTip stay bound to the action (caller toolTip is
    // honoured by re-appending the shortcut, empty never).
    function _enforce() {
        if (root.icon !== "sidebar") root.icon = "sidebar"
        if (root.selected) root.selected = false
        if (root.glyphSize !== 18) root.glyphSize = 18
        if (root.label !== root.actionLabel)
            root.label = Qt.binding(() => root.actionLabel)
    }
    onIconChanged: if (root._ready) root._enforce()
    onSelectedChanged: if (root._ready) root._enforce()
    onGlyphSizeChanged: if (root._ready) root._enforce()
    onToolTipChanged: if (root._ready && root.toolTip.length === 0)
        root.toolTip = Qt.binding(() => root.actionLabel)
    Component.onCompleted: {
        root._enforce()
        root._ready = true
        // F1 restore: stored state wins over the caller's
        // launch default, via the caller's own toggled path.
        var stored = Prefs.sidebarState()
        if (stored >= 0 && (stored === 1) !== root.sidebarOpen)
            root.toggled()
        else
            Prefs.setSidebarState(root.sidebarOpen)
    }
    Shortcut {
        sequence: "Ctrl+Meta+S"
        enabled: root._live
        onActivated: root.toggled()
    }
    onClicked: root.toggled()
}
