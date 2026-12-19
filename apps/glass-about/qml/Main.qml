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
            { label: qsTr("Save Report…"), action: "app:save-report" },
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
        else if (actionId === "save-report") win.saveReport()
    }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
    }
    property bool copied: false
    property string saveStatus: ""
    property bool saveFailed: false
    Timer { id: copiedTimer; interval: 2200
            onTriggered: win.copied = false }
    Timer { id: saveTimer; interval: 4200
            onTriggered: win.saveStatus = "" }
    // Result maps are QVariantMap: keys are dynamic by design.
    // qmllint disable property
    function saveReport() {
        var r = About.saveSummary()
        win.saveFailed = !r["ok"]
        win.saveStatus = r["ok"]
            ? qsTr("Saved to %1").arg(r["path"])
            : r["error"]
        saveTimer.restart()
    }
    // qmllint enable property
    Shortcut { sequence: "Ctrl+S"; onActivated: win.saveReport() }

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
        rowsFlick.contentY = 0
        if (!Theme.reduceMotion) {
            rowsCol.opacity = 0.35; rowsFade.restart()
        }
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
        objectName: "localFocus"
        activeFocusOnTab: true
        Keys.onSpacePressed: gb.clicked()
        Keys.onReturnPressed: gb.clicked()
        border.width: gb.activeFocus ? 2 : 0
        border.color: Theme.accent
        color: gb.selected ? Theme.selection
             : (gbArea.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
        scale: gbArea.pressed && !Theme.reduceMotion ? 0.92 : 1
        Behavior on scale { NumberAnimation { duration: Theme.fadeMs
                                              easing.type: Easing.OutCubic } }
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
                } else if (gb.glyph === "save") {
                    ctx.beginPath(); ctx.moveTo(12, 4); ctx.lineTo(12, 15)
                    ctx.moveTo(7.5, 10.5); ctx.lineTo(12, 15)
                    ctx.lineTo(16.5, 10.5); ctx.stroke()
                    ctx.beginPath(); ctx.moveTo(4.5, 16.5)
                    ctx.lineTo(4.5, 19.5); ctx.lineTo(19.5, 19.5)
                    ctx.lineTo(19.5, 16.5); ctx.stroke()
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
        objectName: "localFocus"
        activeFocusOnTab: true
        Keys.onSpacePressed: tr.clicked()
        Keys.onReturnPressed: tr.clicked()
        Keys.onLeftPressed: if (tr.isCategory && tr.isExpanded)
                                tr.chevronClicked()
        Keys.onRightPressed: if (tr.isCategory && !tr.isExpanded)
                                 tr.chevronClicked()
        border.width: tr.activeFocus ? 2 : 0
        border.color: Theme.accent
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
               anchors.leftMargin: tr.isCategory ? 21 : 34
               anchors.right: parent.right; anchors.rightMargin: 8
               elide: Text.ElideRight
               anchors.verticalCenter: parent.verticalCenter
               text: tr.label
               color: tr.selected ? "white" : Theme.text
               font.family: Theme.font; font.pixelSize: 12
               font.weight: tr.isCategory ? Font.DemiBold : Font.Normal }
        MouseArea { id: trArea; anchors.fill: parent; hoverEnabled: true
                    z: -1; onClicked: tr.clicked() }
        Accessible.role: Accessible.ListItem; Accessible.name: tr.label
    }

    // Floating tree sidebar; traffic lights live inside it.
    GlassSidebar { id: sidebar
                 anchors.top: parent.top; anchors.bottom: parent.bottom
                 anchors.left: parent.left; anchors.margins: 8
                 width: 248
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.top: parent.top; anchors.topMargin: 14; z: 2
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Flickable { anchors.fill: parent; clip: true
                    contentHeight: treeCol.y + treeCol.implicitHeight + 16
                    boundsBehavior: Flickable.StopAtBounds
            Column { id: treeCol
                     anchors.left: parent.left; anchors.right: parent.right
                     anchors.leftMargin: 8; anchors.rightMargin: 8
                     y: 44; spacing: 1
                Repeater { model: About.tree
                    delegate: Column { id: cat
                        required property var modelData
                        required property int index
                        width: parent ? parent.width : 232; spacing: 1
                        TreeRow { label: cat.modelData.name; isCategory: true
                            isExpanded: win.expanded[cat.modelData.name] === true
                            selected: win.catIndex === cat.index
                                      && win.childName.length === 0
                            onClicked: win.select(cat.index, "")
                            onChevronClicked: win.toggleExpand(cat.modelData.name) }
                        Column { visible: height > 1; clip: true
                                 opacity: win.expanded[cat.modelData.name] === true
                                          ? 1 : 0
                                 height: win.expanded[cat.modelData.name] === true
                                         ? implicitHeight : 0
                                 Behavior on height { NumberAnimation {
                                     duration: Theme.springMs
                                     easing.type: Easing.OutCubic } }
                                 Behavior on opacity { NumberAnimation {
                                     duration: Theme.fadeMs } }
                                 width: parent.width; spacing: 1
                            Repeater { model: cat.modelData.children
                                delegate: TreeRow { id: childRow
                                    required property var modelData
                                    label: childRow.modelData.name
                                    selected: win.catIndex === cat.index
                                              && win.childName
                                                 === childRow.modelData.name
                                    onClicked: win.select(cat.index,
                                                          childRow.modelData.name) } } } } } } }

    }

    // Right: device title, overview rows, breadcrumb.
    Item { id: content
           x: sidebar.x + sidebar.width + 8; y: 0
           width: parent.width - x; height: parent.height
        Row { anchors.top: parent.top; anchors.topMargin: 16
              anchors.left: parent.left; anchors.leftMargin: 24
              anchors.right: parent.right; anchors.rightMargin: 190
              spacing: 12
            Text { text: About.deviceName; color: Theme.text
                   elide: Text.ElideRight
                   width: Math.min(implicitWidth,
                                   parent.width - byline.implicitWidth - 12)
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   font.weight: Font.DemiBold }
            Text { id: byline
                   text: qsTr("Vision OS by Open Horizon Lab")
                   color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.callout } }
        Text { anchors.top: parent.top; anchors.topMargin: 17
               anchors.right: parent.right; anchors.rightMargin: 142
               visible: opacity > 0.01
               opacity: (win.copied || win.saveStatus.length > 0) ? 1 : 0
               Behavior on opacity { NumberAnimation {
                   duration: Theme.fadeMs } }
               text: win.saveStatus.length > 0 ? win.saveStatus
                                               : qsTr("Report copied")
               color: win.saveFailed && win.saveStatus.length > 0
                      ? Theme.danger : Theme.accent
               elide: Text.ElideMiddle; width: Math.min(420, win.width - 520)
               horizontalAlignment: Text.AlignRight
               font.family: Theme.font; font.pixelSize: Theme.callout
               font.weight: Font.DemiBold }
        GlassGroup { anchors.top: parent.top; anchors.topMargin: 10
                     anchors.right: parent.right; anchors.rightMargin: 16
            GlyphButton { id: refreshBtn; glyph: "refresh"
                          label: qsTr("Refresh")
                          onClicked: { refreshBtn.spin += 360
                                       About.refresh(); win.copied = false } }
            GlyphButton { glyph: win.copied ? "check" : "copy"
                          label: qsTr("Copy report"); selected: win.copied
                          onClicked: { win.copied = About.copySummary()
                                       if (win.copied) copiedTimer.restart() } }
            GlyphButton { glyph: "save"
                          label: qsTr("Save report to Documents")
                          onClicked: win.saveReport() } }
        Flickable { id: rowsFlick
                    anchors.top: parent.top; anchors.topMargin: 52
                    anchors.bottom: breadcrumb.top
                    anchors.left: parent.left; anchors.right: parent.right
                    clip: true; contentHeight: rowsCol.implicitHeight + 32
                    boundsBehavior: Flickable.StopAtBounds
            Column { id: rowsCol
                     NumberAnimation { id: rowsFade; target: rowsCol
                         property: "opacity"; to: 1
                         duration: Theme.fadeMs
                         easing.type: Easing.OutCubic }
                     anchors.left: parent.left; anchors.right: parent.right
                     anchors.leftMargin: 24; anchors.rightMargin: 24
                     y: 4; spacing: 4
                Text { text: (win.currentNode ? win.currentNode.name : "")
                             + (win.childName.length === 0
                                ? qsTr(" Overview:") : ":")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 12; font.weight: Font.DemiBold
                       bottomPadding: 6 }
                Repeater { model: win.currentNode ? win.currentNode.rows : []
                    delegate: Row { id: kv
                        required property var modelData
                        width: parent ? parent.width : 560; spacing: 12
                        Text { width: 168; horizontalAlignment: Text.AlignRight
                               elide: Text.ElideRight
                               text: kv.modelData.label + ":"
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12 }
                        Text { width: parent.width - 180
                               text: kv.modelData.value
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 12; wrapMode: Text.Wrap } } }
                Item { width: 1; height: 14 }
                // Usage bars stay on the Hardware overview only.
                Column { visible: win.catIndex === 0
                                  && win.childName.length === 0
                         width: parent.width; spacing: 12
                    Repeater { model: [
                            { label: qsTr("Memory"),
                              detail: About.memoryDetail,
                              fraction: About.memoryUsedFraction },
                            { label: qsTr("Storage"),
                              detail: About.storageDetail,
                              fraction: About.storageUsedFraction } ]
                        delegate: Column { id: usage
                            required property var modelData
                            width: parent ? parent.width : 560; spacing: 5
                            Row { id: usageHead; width: parent.width
                                Text { id: usageLabel
                                       text: usage.modelData.label
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: 12
                                       font.weight: Font.DemiBold }
                                Item { height: 1
                                       width: Math.max(0, usageHead.width
                                           - usageLabel.width - 340) }
                                Text { width: 340; elide: Text.ElideRight
                                       horizontalAlignment: Text.AlignRight
                                       text: usage.modelData.detail
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout } }
                            Rectangle { width: parent.width; height: 6; radius: 3
                                        color: Theme.off
                                Rectangle { height: parent.height; radius: 3
                                    color: Theme.accent
                                    width: usage.modelData.fraction > 0
                                        ? Math.max(6, parent.width
                                           * Math.min(1, usage.modelData.fraction))
                                        : 0
                                    Behavior on width { NumberAnimation {
                                        duration: Theme.springMs
                                        easing.type: Easing.OutCubic } } } } } } }
                Text { width: parent.width; wrapMode: Text.Wrap
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       text: qsTr("Serial numbers and network addresses are never collected.") } } }
        // Bottom breadcrumb: device > category (> child).
        Item { id: breadcrumb
               anchors.bottom: parent.bottom
               anchors.left: parent.left; anchors.right: parent.right
               height: 30
            Rectangle { anchors.top: parent.top; anchors.left: parent.left
                        anchors.right: parent.right; height: 1
                        color: Theme.separator }
            Row { anchors.left: parent.left; anchors.leftMargin: 24
                  anchors.verticalCenter: parent.verticalCenter; spacing: 6
                Canvas { id: crumbCanvas; width: 15; height: 15
                    anchors.verticalCenter: parent.verticalCenter
                    property bool dk: Theme.dark
                    onDkChanged: requestPaint()
                    onPaint: {
                        var ctx = getContext("2d"); ctx.reset()
                        ctx.strokeStyle = Theme.muted; ctx.lineWidth = 1.4
                        ctx.lineJoin = "round"
                        ctx.beginPath()
                        ctx.moveTo(2, 2.5); ctx.lineTo(13, 2.5)
                        ctx.lineTo(13, 10); ctx.lineTo(2, 10)
                        ctx.closePath(); ctx.stroke()
                        ctx.beginPath(); ctx.moveTo(5.5, 13.5)
                        ctx.lineTo(9.5, 13.5); ctx.stroke()
                        ctx.beginPath(); ctx.moveTo(7.5, 10)
                        ctx.lineTo(7.5, 13.5); ctx.stroke()
                    } }
                Text { text: About.deviceName; color: Theme.muted
                       elide: Text.ElideRight
                       width: Math.min(implicitWidth, 180)
                       font.family: Theme.font; font.pixelSize: 12
                       anchors.verticalCenter: parent.verticalCenter }
                Text { text: "›"; color: Theme.muted
                       font.family: Theme.font; font.pixelSize: 12
                       anchors.verticalCenter: parent.verticalCenter }
                Text { text: win.category ? win.category.name : ""
                       color: win.childName.length === 0 ? Theme.text
                                                         : Theme.muted
                       font.family: Theme.font; font.pixelSize: 12
                       anchors.verticalCenter: parent.verticalCenter
                    MouseArea { anchors.fill: parent; anchors.margins: -4
                                enabled: win.childName.length > 0
                                onClicked: win.select(win.catIndex, "") } }
                Text { visible: win.childName.length > 0; text: "›"
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 12
                       anchors.verticalCenter: parent.verticalCenter }
                Text { visible: win.childName.length > 0
                       text: win.childName; color: Theme.text
                       font.family: Theme.font; font.pixelSize: 12
                       anchors.verticalCenter: parent.verticalCenter } } } }
}
