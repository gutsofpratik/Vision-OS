import QtQuick
import GlassShell
// Glass search capsule: magnifier glyph + field, prototype grammar.
Rectangle {
    id: root
    property alias text: input.text
    property string placeholder: "Search"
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
    property bool gridArrows: false
    readonly property bool fieldFocused: input.activeFocus
    height: 44; radius: 22; color: Theme.card
    border.color: input.activeFocus ? Theme.accent : Theme.hairline
    border.width: input.activeFocus ? 2 : 1
    Behavior on border.color { ColorAnimation { duration: Theme.fadeMs } }
    Behavior on border.width { NumberAnimation { duration: Theme.fadeMs
        easing.type: Easing.OutQuint } }
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    function forceActiveFocus() { input.forceActiveFocus() }
    function clear() { input.text = "" }
    SystemIcon { id: glyph; visible: root.showIcon; name: "search"
        width: 17; height: 17; color: Theme.muted
        anchors.left: parent.left; anchors.leftMargin: 15
        anchors.verticalCenter: parent.verticalCenter }
    TextInput { id: input; clip: true; color: Theme.text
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
            if (root.gridArrows) {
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
            root.escapePressed(); event.accepted = true } }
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
}
