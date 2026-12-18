pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassAbout

// System Information (Pratik refs Dec 18): floating inset tree
// sidebar — Hardware / Network / Software, expandable children,
// blue selected pill — right side label:value overview read live
// from this Linux device, bottom breadcrumb. No serial numbers,
// MAC or IP addresses are collected.
GlassWindow {
    id: win
    width: 920; height: 640; minimumWidth: 860; minimumHeight: 560; visible: true
    title: qsTr("System Information")
    color: "transparent"
    appId: "org.glassos.About"; appName: qsTr("System Information")
    // No sub-dialog: this window IS the details surface and nothing
    // here is destructive; Help > About is the core GlassWindow one.
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Refresh"), action: "app:refresh" },
            { label: qsTr("Copy Report"), action: "app:copy-report" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About System Information"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "refresh") { About.refresh(); win.copied = false }
        else if (actionId === "copy-report") {
            win.copied = About.copySummary()
            if (win.copied) copiedTimer.restart() }
    }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
    }
    property bool copied: false
    Timer { id: copiedTimer; interval: 2200
            onTriggered: win.copied = false }

    // Selection: category index + child name ("" = category overview).
    property int catIndex: 0
    property string childName: ""
    property var expanded: ({ "Hardware": true, "Network": true,
                              "Software": true })
    readonly property var category: About.tree.length > win.catIndex
                                    ? About.tree[win.catIndex] : null
    readonly property var currentNode: {
        if (!win.category) return null
        if (win.childName.length === 0) return win.category
        for (var i = 0; i < win.category.children.length; ++i)
            if (win.category.children[i].name === win.childName)
                return win.category.children[i]
        return win.category
    }
    function select(cat, child) {
        if (cat === win.catIndex && child === win.childName) return
        win.catIndex = cat; win.childName = child
        if (!Theme.reduceMotion) rowsFade.restart()
    }
    function toggleExpand(name) {
        var e = Object.assign({}, win.expanded)
        e[name] = !e[name]; win.expanded = e
    }

    // Toolbar glyph button, locally drawn (shared GlassIcon has no
    // refresh/copy names, which rendered as empty rings).
    component GlyphButton: Rectangle {
        id: gb
        property string glyph: "refresh"
        property string label: ""
        property bool selected: false
        property real spin: 0
        signal clicked()
        implicitWidth: 34; implicitHeight: 28; radius: 14
        color: gb.selected ? Theme.selection
             : (gbArea.containsMouse ? Theme.hover : "transparent")
        Canvas { id: gbCanvas
            anchors.centerIn: parent; width: 17; height: 17
            rotation: gb.spin
            Behavior on rotation { NumberAnimation {
                duration: Theme.springMs; easing.type: Easing.OutCubic } }
            antialiasing: true
            // Repaint when the glyph/state/theme changes (copy -> check).
            property string g: gb.glyph
            property bool sel: gb.selected
            property bool dk: Theme.dark
            onGChanged: requestPaint()
            onSelChanged: requestPaint()
            onDkChanged: requestPaint()
            onPaint: {
                var ctx = getContext("2d"); ctx.reset()
                var s = width / 24; ctx.scale(s, s)
                ctx.strokeStyle = gb.selected ? Theme.accent : Theme.text
                ctx.lineWidth = 2.0; ctx.lineCap = "round"; ctx.lineJoin = "round"
                if (gb.glyph === "check") {
                    ctx.beginPath(); ctx.moveTo(4.5, 12.8); ctx.lineTo(9.5, 17.8)
                    ctx.lineTo(19.5, 6.8); ctx.stroke()
                } else if (gb.glyph === "copy") {
                    ctx.beginPath()
                    ctx.moveTo(9, 9); ctx.lineTo(19, 9)
                    ctx.arcTo(20.5, 9, 20.5, 10.5, 1.5)
                    ctx.lineTo(20.5, 18.5); ctx.arcTo(20.5, 20, 19, 20, 1.5)
                    ctx.lineTo(10.5, 20); ctx.arcTo(9, 20, 9, 18.5, 1.5)
                    ctx.closePath(); ctx.stroke()
                    ctx.beginPath(); ctx.moveTo(15, 5.5); ctx.lineTo(6, 5.5)
                    ctx.arcTo(4.5, 5.5, 4.5, 7, 1.5); ctx.lineTo(4.5, 15)
                    ctx.stroke()
                } else {
                    ctx.beginPath(); ctx.arc(12, 12, 7.5, -0.4, Math.PI * 1.45)
                    ctx.stroke()
                    ctx.beginPath(); ctx.moveTo(19.8, 5.2); ctx.lineTo(19.6, 10.4)
                    ctx.lineTo(14.6, 9.2); ctx.stroke()
                }
            } }
        MouseArea { id: gbArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: gb.clicked() }
        Accessible.role: Accessible.Button; Accessible.name: gb.label
    }

    // One tree row (category or child).
    component TreeRow: Rectangle {
        id: tr
        property string label: ""
        property bool selected: false
        property bool isCategory: false
        property bool isExpanded: true
        signal clicked()
        signal chevronClicked()
        width: parent ? parent.width : 220; height: 24; radius: 7
        scale: trArea.pressed && !Theme.reduceMotion ? 0.98 : 1
        Behavior on scale { NumberAnimation { duration: Theme.fadeMs
                                              easing.type: Easing.OutCubic } }
        color: tr.selected ? Theme.accent
             : (trArea.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        GlassIcon { visible: tr.isCategory
            anchors.left: parent.left; anchors.leftMargin: 5
            anchors.verticalCenter: parent.verticalCenter
            name: "chevron-right"
            rotation: tr.isExpanded ? 90 : 0
            Behavior on rotation { NumberAnimation { duration: Theme.springMs
                                                     easing.type: Easing.OutCubic } }
            width: 11; height: 11
            color: tr.selected ? "white" : Theme.muted
            MouseArea { anchors.fill: parent; anchors.margins: -4
                        onClicked: tr.chevronClicked() } }
        Text { anchors.left: parent.left
