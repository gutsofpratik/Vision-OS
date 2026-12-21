import QtQuick
import GlassShell
import GlassUI as GlassUI
// Prototype Control Centre tile: capsule glass card, circular glyph that
// turns blue glass when ON (grey when OFF), label + quiet subtitle. No
// switch pill. actionMode = one-shot action (chevron, never pretends to
// be a state). Unavailable stays grey, dimmed, inert.
Rectangle {
    id: root
    property string label: ""
    property string subtitle: ""
    property string icon: "check"
    property bool on: false
    property bool enabled: true
    property bool actionMode: false
    signal toggled(bool value)
    // Batch44: tiles sit on the Accessibility panel's
    // Clear veil over wallpaper; subtitle/off glyph sat
    // at muted white 0.72 with no halo, washed over the
    // pale band in Dark. Same CC batch43 recipe as the
    // panel: Dark muted white 0.88 + Outline black 0.65
    // halo + DemiBold subtitle, Light dark ink + Raised
    // white halo + regular. No scrim/slab, veil untouched.
    readonly property color tileMuted: Theme.increaseContrast
        || Theme.light ? Theme.muted : Qt.rgba(1, 1, 1, 0.88)
    readonly property int tileTextStyle: Theme.light
        ? Text.Raised : Text.Outline
    readonly property color tileHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.65)
    readonly property int tileMutedWeight: Theme.light
        ? Font.Normal : Font.DemiBold
    signal activated()
    height: 64; radius: height / 2
    color: area.containsMouse && root.enabled ? Theme.cardHover : Theme.card
    border.color: root.activeFocus ? Theme.focusRing : Theme.hairline
    border.width: root.activeFocus ? 1 : 1
    opacity: root.enabled ? 1.0 : 0.5
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    // Jelly press: squash Y, stretch X (volume-preserving).
    transform: Scale { origin.x: root.width / 2; origin.y: root.height / 2
        xScale: area.pressed && root.enabled && !Theme.reduceMotion ? 1.0 + Theme.jellySquash : 1.0
        yScale: area.pressed && root.enabled && !Theme.reduceMotion ? 1.0 - Theme.jellySquash : 1.0
        Behavior on xScale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springJelly
            damping: Theme.jellyDamping; epsilon: 0.002 } }
        Behavior on yScale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springJelly
            damping: Theme.jellyDamping; epsilon: 0.002 } } }
    Accessible.role: root.actionMode ? Accessible.Button : Accessible.CheckBox
    Accessible.name: root.label
    Accessible.description: root.subtitle
    Accessible.checked: root.on
    Accessible.onPressAction: root.press()
    // Full Keyboard Access / Keyboard navigation (Theme, live):
    // Tab stops in shell panels exist only while either row is on.
    activeFocusOnTab: root.enabled && Theme.keyboardNavigation
    Keys.onSpacePressed: root.press()
    Keys.onReturnPressed: root.press()
    Keys.onEnterPressed: root.press() // keypad Enter
    function press() {
        if (!root.enabled) return
        if (root.actionMode) root.activated()
        else root.toggled(!root.on)
    }
    // Dwell control (Accessibility > Pointer Control, Theme live):
    // resting the pointer here clicks after a pause; moving more
    // than a few px restarts the pause, leaving cancels it, and it
    // fires once per entry. The bar shows the pause filling.
    property real dwellProgress: 0
    property bool dwellDone: false
    property real dwellX: 0
    property real dwellY: 0
    NumberAnimation { id: dwellAnim; target: root
        property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
        onFinished: { root.dwellDone = true
            if (Theme.dwellControl) root.press() } }
    function dwellStart(x, y) {
        root.dwellX = x; root.dwellY = y
        if (Theme.dwellControl && root.enabled && !root.dwellDone)
            dwellAnim.restart()
    }
    function dwellCancel() {
        dwellAnim.stop(); root.dwellProgress = 0
        root.dwellDone = false
    }
    GlassEdge { anchors.fill: parent; radius: root.radius }
    Rectangle { id: circle; width: 38; height: 38; radius: 19
        anchors.left: parent.left; anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        color: root.on && root.enabled && !root.actionMode ? Theme.accent : Theme.off
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
GlassEdge { anchors.fill: parent; radius: parent.radius }
        GlassUI.GlassIcon { anchors.centerIn: parent; name: root.icon
               weight: root.on && root.enabled && !root.actionMode ? "fill" : "bold"
               width: 19; height: 19
               // Batch69: off glyph at muted ink (Light black
               // 0.62) washed out -- sparse 1px strokes (Zoom
               // expand brackets) on the pale off disc over
               // lavender, same study wallpaper, while the
               // haloed label/subtitle beside it stayed crisp
               // (NC snooze/dismiss pills, urgency dot, CC
               // mirror/transport, lock battery/avatar, Search
               // chips, Dock stack all judged defined). Full
               // Theme.text ink + existing tileHalo, the
               // batch43/44 recipe; subtitle stays muted.
               color: root.on && root.enabled && !root.actionMode ? "white" : Theme.text
               haloColor: root.on && root.enabled && !root.actionMode
                          ? "transparent" : root.tileHalo
               Behavior on color { ColorAnimation {
                   duration: Theme.fadeMs } } } }
    Column { anchors.left: circle.right; anchors.leftMargin: 10
             anchors.right: chevron.visible ? chevron.left : parent.right
             anchors.rightMargin: 10
             anchors.verticalCenter: parent.verticalCenter; spacing: 1
        Text { text: root.label; color: Theme.text; elide: Text.ElideRight
               style: root.tileTextStyle; styleColor: root.tileHalo
               Accessible.ignored: true // name/description on tile
               width: parent.width
               font.family: Theme.font; font.pixelSize: Theme.fontSize; font.bold: true }
        Text { text: root.subtitle !== "" ? root.subtitle : ""
               visible: root.subtitle !== ""
               Accessible.ignored: true
               color: root.tileMuted; elide: Text.ElideRight; width: parent.width
               style: root.tileTextStyle; styleColor: root.tileHalo
               font.weight: root.tileMutedWeight
               font.family: Theme.font; font.pixelSize: Theme.subhead } }
    GlassUI.GlassIcon { id: chevron; visible: root.actionMode
        name: root.actionMode ? "chevron-right" : ""
        width: 16; height: 16; color: Theme.text // batch69, as above
        haloColor: root.tileHalo
        anchors.right: parent.right; anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter }
    Loader { anchors.fill: parent
        active: root.dwellProgress > 0 && !root.dwellDone
        sourceComponent: Item { Rectangle { height: 3; radius: 1.5
            color: Theme.focusRing
            x: 24; y: parent.height - 8
            width: (parent.width - 48) * root.dwellProgress } } }
    MouseArea { id: area; anchors.fill: parent; enabled: root.enabled
                hoverEnabled: true
                onEntered: root.dwellStart(mouseX, mouseY)
                onExited: root.dwellCancel()
                onPositionChanged: mouse => {
                    if (Math.abs(mouse.x - root.dwellX) > 8
                            || Math.abs(mouse.y - root.dwellY) > 8)
                        root.dwellStart(mouse.x, mouse.y) }
                onClicked: root.press() }
}
