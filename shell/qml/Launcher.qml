pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassShell
// Prototype launcher: clear glass panel, search capsule centred at top,
// quiet icon grid with real resolved icons. Type to filter, arrows move,
// Enter launches, Escape closes.
Window {
    id: win
    objectName: "launcher"; property bool open: ShellState.launcherOpen
    visible: open || panel.opacity > 0.01; color: "transparent"
    flags: Qt.FramelessWindowHint; width: 896; height: 648
    property var appEntries: []
    property string status: ""
    function filtered(t) {
        var q = t.trim().toLowerCase(), out = []
        for (var i = 0; i < win.appEntries.length; ++i) {
            var a = win.appEntries[i]
            if (q === "" || (a.name + " " + a.keywords + " " + a.comment
                    + " " + a.categories).toLowerCase().indexOf(q) >= 0)
                out.push(a)
        }
        return out
    }

    // QA only: sandbox has no installed Glass apps; with qa/icon-dir set,
    // screenshot the shipped 20 with MacTahoe alias icons. Inert live.
    function qaEntries() {
        var dir = ShellPrefs.getString("qa/icon-dir", "")
        if (dir === "") return null
        var apps = [["About","apps/scalable/info.svg"],
            ["Archive","apps/scalable/file-roller.svg"],
            ["Calculator","apps/scalable/accessories-calculator.svg"],
            ["Calendar","apps/scalable/calendar-blue-31.svg"],
            ["Camera","apps/scalable/accessories-camera.svg"],
            ["Clock","apps/scalable/preferences-system-time.svg"],
            ["Disks","devices/scalable/drive-harddisk.svg"],
            ["Files","places/scalable/folder-blue.svg"],
            ["Activity Monitor","apps/scalable/utilities-system-monitor.svg"],
            ["Music","apps/scalable/elisa.svg"],
            ["Notes","apps/scalable/org.gnome.Notes.svg"],
            ["Photos","apps/scalable/org.gnome.Loupe.svg"],
            ["Reminders","apps/scalable/gnome-todo.svg"],
            ["Screenshot","apps/scalable/accessories-screenshot.svg"],
            ["Settings","apps/scalable/preferences-system.svg"],
            ["Store","apps/scalable/synaptic.svg"],
            ["Terminal","apps/scalable/utilities-terminal.svg"],
            ["Text Editor","apps/scalable/accessories-text-editor.svg"],
            ["Translate","apps/scalable/accessories-dictionary.svg"],
            ["Weather","apps/scalable/org.gnome.Weather.svg"]]
        return apps.map(function(a, i) {
            return { name: a[0], comment: "", keywords: "", categories: "",
                     exec: "", index: i, icon: dir + "/" + a[1] } })
    }
    function launchEntry(a) {
        if (!a) return
        if (Apps.launch(a.index)) ShellState.closeOverlays()
        else win.status = "Couldn't open " + a.name
    }
    GlassPanel { id: panel
        opacity: win.open ? 1 : 0
        scale: win.open ? 1 : 0.96
        transformOrigin: Item.Center
        transform: Translate { y: win.open ? 0 : -14
            Behavior on y { SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { NumberAnimation {
            duration: win.open ? Theme.panelInMs : Theme.panelOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        anchors.fill: parent; anchors.margins: 8
        Column { anchors.fill: parent; anchors.margins: 28; spacing: 22
            TextFieldLike { id: field; width: 360; height: 44
                anchors.horizontalCenter: parent.horizontalCenter
                placeholder: "Search"
                onTextChanged: grid.currentIndex = grid.count > 0 ? 0 : -1
                onAccepted: win.launchEntry(grid.model[grid.currentIndex])
                onNavigate: dir => {
                    if (grid.count === 0) return
                    var step = dir * 7
                    grid.currentIndex = Math.max(0, Math.min(
                        grid.count - 1, grid.currentIndex + step))
                }
                onEscapePressed: ShellState.closeOverlays() }
            Item { width: parent.width; height: parent.height - 110
                GridView { id: grid; anchors.fill: parent
                    cellWidth: 120; cellHeight: 122; clip: true
                    model: win.filtered(field.text)
                    delegate: Item { id: cell; required property var modelData
                        required property int index
                        width: 120; height: 122
                        property real entered: 0
                        opacity: entered
                        transform: Translate { y: (1 - cell.entered) * 14 }
                        SequentialAnimation {
                            PauseAnimation {
                                duration: Math.min(cell.index, 13) * 24 }
                            NumberAnimation { target: cell
                                property: "entered"; from: 0; to: 1
                                duration: 380; easing.type: Easing.OutQuint }
                            running: true }
                        Rectangle { anchors.fill: parent; anchors.margins: 4
                            radius: 20
                            color: cell.index === grid.currentIndex
                                   ? Theme.card : "transparent"
                            border.color: cell.index === grid.currentIndex
                                          ? Theme.hairline : "transparent"
                            border.width: 1
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } } }
                        Column { anchors.centerIn: parent; spacing: 8
                            scale: cellMouse.pressed ? 0.92 : 1.0
                            Behavior on scale { SpringAnimation {
                                spring: Theme.springSnap
                                damping: Theme.springDamping
                                epsilon: 0.002 } }
                            Item { width: 72; height: 72
                                anchors.horizontalCenter: parent.horizontalCenter
                                Rectangle { anchors.fill: parent; radius: 17
                                    color: Theme.card
                                    visible: iconImg.status === Image.Error
                                             || !cell.modelData.icon }
                                Image { id: iconImg; anchors.centerIn: parent
                                    width: 72; height: 72
                                    source: cell.modelData.icon
                                            ? "file://" + cell.modelData.icon : ""
                                    sourceSize.width: 144
                                    sourceSize.height: 144
                                    visible: status === Image.Ready }
                                Text { anchors.centerIn: parent
                                    color: Theme.text
                                    text: cell.modelData.name.charAt(0)
                                              .toUpperCase()
                                    visible: !cell.modelData.icon
                                              || iconImg.status === Image.Error
                                    font.family: Theme.font
                                    font.pixelSize: 26; font.bold: true } }
                            Text { text: cell.modelData.name; color: Theme.text
                                   font.family: Theme.font; font.pixelSize: 12
                                   width: 108
                                   horizontalAlignment: Text.AlignHCenter
                                   elide: Text.ElideRight } }
                        MouseArea { id: cellMouse; anchors.fill: parent
                            hoverEnabled: true
                            onEntered: grid.currentIndex = cell.index
                            onClicked: win.launchEntry(cell.modelData) } }
                }
                Text { anchors.centerIn: parent; visible: grid.count === 0
                    text: field.text.trim() === "" ? "No applications yet"
                          : "No apps match “" + field.text.trim() + "”"
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: 13 }
            }
            Text { text: win.status; visible: win.status !== ""
                   color: Theme.muted; height: 16
                   anchors.horizontalCenter: parent.horizontalCenter
                   font.family: Theme.font; font.pixelSize: 12 }
        }
    }
    Shortcut { sequence: "Escape"; onActivated: ShellState.closeOverlays() }
    onVisibleChanged: if (visible) {
        Apps.reload()
        win.appEntries = win.qaEntries() || Apps.entries()
        win.status = ""
        field.clear()
        grid.currentIndex = grid.count > 0 ? 0 : -1
        field.forceActiveFocus()
    }
}
