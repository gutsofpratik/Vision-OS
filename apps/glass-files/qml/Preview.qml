import QtQuick
import QtQuick.Window
import GlassUI
// System document viewer window (glass-preview). Not an app:
// it exists only while a document is open, reached through
// the NoDisplay org.glassos.Preview handler (Files double-
// click / Quick Look Open / xdg-open defaults). PDF pages are
// real Poppler renders; Office/ODF/EPUB show the labelled
// reading view from DocView -- never a fake layout.
// batch1147 (Testing1144 F1-F10): window-wide keys, live
// appearance/a11y prefs, zoom that actually enlarges, named
// loading/error/empty states, AT names + tooltips, context
// menu + selectable reader + scrollbars + image zoom/pan,
// narrow/RTL/long-name grammar, Clear/Tinted material with
// no rest frost strip, virtualised PlainText reader, and
// restore/watch lifecycle from previewmain.cpp.
GlassWindow {
    id: win
    width: 880; height: 640
    minimumWidth: 560; minimumHeight: 420
    visible: true
    title: DocPreview.fileName || qsTr("Preview")
    appId: "org.glassos.Preview"; appName: qsTr("Preview")
    color: "transparent"
    LayoutMirroring.enabled:
        Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    property int page: 1
    property int dpi: 150
    property real imageZoom: 1
    property string pageUrl: ""
    property string pageError: ""
    property int imageRev: 0
    property bool _editing: false // reader selection has focus
    property var readerRows: []
    property real _maxTabWidth: 0
    readonly property bool isPdf: DocPreview.kind === "pdf"
    readonly property bool isImage: DocPreview.kind === "image"
    readonly property bool hasError: !DocPreview.ok
        || win.pageError.length > 0 || DocPreview.fileGone
    readonly property int zoomPercent: win.isPdf
        ? Math.round(win.dpi / 150 * 100)
        : Math.round(win.imageZoom * 100)
    readonly property Flickable activeFlick: win.isPdf ? pdfFlick
        : win.isImage ? imgFlick : reader
    function showPage(p) {
        if (!win.isPdf) return
        page = Math.max(1, Math.min(DocPreview.pageCount, p))
        var url = DocPreview.renderPage(page, dpi)
        pageUrl = url
        pageError = url.length > 0 ? "" : DocPreview.pageError()
        saveState()
    }
    function zoomBy(steps) {
        if (win.isPdf) {
            dpi = Math.max(72, Math.min(300, dpi + steps * 36))
            showPage(page)
        } else if (win.isImage) {
            imageZoom = Math.max(0.25,
                Math.min(4, imageZoom * (steps > 0 ? 1.25 : 0.8)))
            saveState()
        }
    }
    function zoomFit() {
        if (win.isPdf) { dpi = 150; showPage(page) }
        else if (win.isImage) { imageZoom = 1; saveState() }
    }
    function scrollBy(frac) {
        var f = win.activeFlick
        if (!f) return
        var maxY = Math.max(0, f.contentHeight - f.height)
        f.contentY = Math.max(0,
            Math.min(maxY, f.contentY + frac * f.height))
    }
    function scrollToEdge(end) {
        var f = win.activeFlick
        if (!f) return
        f.contentY = end
            ? Math.max(0, f.contentHeight - f.height) : 0
    }
    function saveState() {
        DocPreview.saveViewState(win.page, win.dpi,
            win.activeFlick ? win.activeFlick.contentY : 0)
    }
    function rebuildRows() {
        var rows = [], maxTab = 0
        var secs = DocPreview.sections
        for (var i = 0; i < secs.length; ++i) {
            if (secs[i].heading.length > 0)
                rows.push({ heading: true, text: secs[i].heading })
            for (var j = 0; j < secs[i].lines.length; ++j) {
                var line = secs[i].lines[j]
                var tab = line.indexOf("\t") >= 0
                if (tab) maxTab = Math.max(maxTab, line.length * 7.2)
                rows.push({ heading: false, text: line, tabRow: tab })
            }
        }
        _maxTabWidth = maxTab
        readerRows = rows
    }
    onClosing: saveState()
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        var st = DocPreview.viewState()
        if (st.dpi) dpi = Math.max(72, Math.min(300, st.dpi))
        rebuildRows()
        showPage(st.page ? st.page : 1)
        if (st.scrollY && win.activeFlick)
            win.activeFlick.contentY = st.scrollY
        content.forceActiveFocus()
    }
    Connections {
        target: Prefs
        function onDarkChanged() { Theme.dark = Prefs.dark }
        function onAccentChanged() { Theme.accent = Prefs.accent }
        function onGlassAlphaChanged() {
            Theme.glassAlpha = Prefs.glassAlpha }
        function onReduceTransparencyChanged() {
            Theme.reduceTransparency = Prefs.reduceTransparency }
        function onIncreaseContrastChanged() {
            Theme.increaseContrast = Prefs.increaseContrast }
        function onReduceMotionChanged() {
            Theme.reduceMotion = Prefs.reduceMotion }
    }
    Connections {
        target: DocPreview
        function onChanged() { win.rebuildRows() }
        function onFileChanged() {
            // Replaced on disk: re-render/reload in place,
            // keeping page and zoom (macOS Preview notices).
            win.imageRev++
            if (win.isPdf) win.showPage(win.page)
        }
        function onRaiseRequested() {
            win.raise(); win.requestActivate()
        }
    }
    // F1: window-wide keys -- a toolbar click or Tab must not
    // kill page/scroll/Esc. Space/Return stay on the focused
    // button; reader selection keeps its own arrows.
    Shortcut { sequence: "Left"; enabled: !win._editing
               onActivated: win.showPage(win.page - 1) }
    Shortcut { sequence: "Right"; enabled: !win._editing
               onActivated: win.showPage(win.page + 1) }
    Shortcut { sequence: "PgUp"; enabled: !win._editing
               onActivated: win.isPdf
                   ? win.showPage(win.page - 1) : win.scrollBy(-0.9) }
    Shortcut { sequence: "PgDown"; enabled: !win._editing
               onActivated: win.isPdf
                   ? win.showPage(win.page + 1) : win.scrollBy(0.9) }
    Shortcut { sequence: "Home"; enabled: !win._editing
               onActivated: win.scrollToEdge(false) }
    Shortcut { sequence: "End"; enabled: !win._editing
               onActivated: win.scrollToEdge(true) }
    Shortcut { sequence: "Escape"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl++"; onActivated: win.zoomBy(1) }
    Shortcut { sequence: "Ctrl+-"; onActivated: win.zoomBy(-1) }
    Shortcut { sequence: "Ctrl+0"; onActivated: win.zoomFit() }
    // Toolbar row under the traffic lights: title, honest-scope
    // note, PDF page controls.
    GlassToolbar {
        anchors.left: parent.left; anchors.right: parent.right
        anchors.top: parent.top; height: Theme.toolbarHeight; z: 2
        // Frost only once content actually scrolls under it.
        scrolled: win.activeFlick !== null
                  && win.activeFlick.contentY > 0
        TrafficLights { anchors.left: parent.left
                        anchors.leftMargin: 20
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Column {
            id: titleCol
            anchors.left: parent.left; anchors.leftMargin: 84
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(0, parent.width - 84
                            - controls.width - 24)
            spacing: 1
            HoverHandler { id: titleHover }
            GlassTooltip {
                // Full name + path: long/duplicate basenames
                // stay recoverable and distinguishable.
                text: DocPreview.path
                shown: titleHover.hovered; above: false }
            Text {
                textFormat: Text.PlainText
                text: DocPreview.title || DocPreview.fileName
                color: Theme.text; font.family: Theme.font
                font.pixelSize: Theme.title3
                font.weight: Font.DemiBold
                elide: Text.ElideMiddle; width: parent.width
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                Accessible.description: DocPreview.path
            }
            Text {
                textFormat: Text.PlainText
                text: DocPreview.note
                visible: text.length > 0
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead
                elide: Text.ElideRight; width: parent.width
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
        }
        Row {
            id: controls
            // 48: clear of GlassWindow's tile button (top-right)
            anchors.right: parent.right; anchors.rightMargin: 48
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            visible: DocPreview.ok && (win.isPdf || win.isImage)
            Item {
                visible: win.isPdf
                width: prevBtn.implicitWidth
                height: prevBtn.implicitHeight
                anchors.verticalCenter: parent.verticalCenter
                HoverHandler { id: prevHover }
                GlassButton {
                    id: prevBtn
                    label: qsTr("‹"); small: true
                    accessibleName: qsTr("Previous page")
                    enabled: win.page > 1
                    onClicked: win.showPage(win.page - 1)
                }
                GlassTooltip { text: qsTr("Previous page")
                    shown: prevHover.hovered; above: false }
            }
            Text {
                textFormat: Text.PlainText
                visible: win.isPdf
                text: qsTr("%1 of %2").arg(win.page)
                          .arg(DocPreview.pageCount)
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout
                anchors.verticalCenter: parent.verticalCenter
                Accessible.role: Accessible.StaticText
                Accessible.name: qsTr("Page %1 of %2")
                    .arg(win.page).arg(DocPreview.pageCount)
            }
            Item {
                visible: win.isPdf
                width: nextBtn.implicitWidth
                height: nextBtn.implicitHeight
                anchors.verticalCenter: parent.verticalCenter
                HoverHandler { id: nextHover }
                GlassButton {
                    id: nextBtn
                    label: qsTr("›"); small: true
                    accessibleName: qsTr("Next page")
                    enabled: win.page < DocPreview.pageCount
                    onClicked: win.showPage(win.page + 1)
                }
                GlassTooltip { text: qsTr("Next page")
                    shown: nextHover.hovered; above: false }
            }
            Item {
                width: outBtn.implicitWidth
                height: outBtn.implicitHeight
                anchors.verticalCenter: parent.verticalCenter
                HoverHandler { id: outHover }
                GlassButton {
                    id: outBtn
                    label: qsTr("−"); small: true
                    accessibleName: qsTr("Zoom out")
                    enabled: win.isPdf ? win.dpi > 72
                                       : win.imageZoom > 0.25
                    onClicked: win.zoomBy(-1)
                }
                GlassTooltip { text: qsTr("Zoom out")
                    shown: outHover.hovered; above: false }
            }
            Text {
                textFormat: Text.PlainText
                text: qsTr("%1%").arg(win.zoomPercent)
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout
                anchors.verticalCenter: parent.verticalCenter
                Accessible.role: Accessible.StaticText
                Accessible.name: qsTr("Zoom %1 percent")
                    .arg(win.zoomPercent)
            }
            Item {
                width: inBtn.implicitWidth
                height: inBtn.implicitHeight
                anchors.verticalCenter: parent.verticalCenter
                HoverHandler { id: inHover }
                GlassButton {
                    id: inBtn
                    label: qsTr("+"); small: true
                    accessibleName: qsTr("Zoom in")
                    enabled: win.isPdf ? win.dpi < 300
                                       : win.imageZoom < 4
                    onClicked: win.zoomBy(1)
                }
                GlassTooltip { text: qsTr("Zoom in")
                    shown: inHover.hovered; above: false }
            }
        }
    }
    Item {
        id: content
        anchors.fill: parent
        anchors.topMargin: Theme.toolbarHeight
        focus: true
        // Error card: malformed/unsupported is a state, not a crash.
        // Default GlassPanel fill follows Clear/Tinted glassAlpha
        // (charcoal dark / milky light) -- no opaque slab.
        GlassPanel {
            anchors.centerIn: parent
            visible: win.hasError
            width: Math.min(parent.width - 80, 520)
            height: errCol.implicitHeight + 40
            radius: Theme.radiusPanel
            Column {
                id: errCol
                anchors.centerIn: parent
                width: parent.width - 48; spacing: 8
                Text {
                    textFormat: Text.PlainText
                    text: DocPreview.fileGone
                        ? qsTr("“%1” was moved or deleted")
                              .arg(DocPreview.fileName)
                        : qsTr("Could not open “%1”")
                              .arg(DocPreview.fileName)
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.title3
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap; width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
                Text {
                    textFormat: Text.PlainText
                    text: DocPreview.fileGone
                        ? qsTr("The file changed on disk while "
                               + "it was open.")
                        : win.pageError.length > 0
                              ? win.pageError : DocPreview.error
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.callout
                    wrapMode: Text.WordWrap; width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
                GlassButton {
                    label: qsTr("Close"); primary: true
                    anchors.horizontalCenter: parent.horizontalCenter
                    onClicked: win.close()
                }
            }
        }
        // PDF: real rendered page. Display width grows with
        // zoom past fit-width so + enlarges and pans (F3).
        Flickable {
            id: pdfFlick
            anchors.fill: parent; clip: true
            visible: DocPreview.ok && win.isPdf && !win.hasError
            readonly property real fitWidth: Math.max(0, width - 48)
            contentWidth: Math.max(width, pageImg.width + 48)
            contentHeight: Math.max(height, pageImg.height + 32)
            onContentYChanged: win.saveState()
            Rectangle {
                id: pageFrame
                x: pageImg.x - 1; y: pageImg.y - 1
                width: pageImg.width + 2
                height: pageImg.height + 2
                color: "white"
                border.color: Theme.hairline
                border.width: Theme.hairlineWidth
                visible: pageImg.status === Image.Ready
            }
            Image {
                id: pageImg
                source: win.pageUrl
                asynchronous: true; cache: false
                fillMode: Image.PreserveAspectFit
                width: pdfFlick.fitWidth * win.dpi / 150
                height: implicitHeight > 0
                    ? width * implicitHeight
                          / Math.max(1, implicitWidth) : 0
                x: Math.max(24, (pdfFlick.width - width) / 2)
                y: 16
                Accessible.role: Accessible.Graphic
                Accessible.name: qsTr("Page %1 of %2")
                    .arg(win.page).arg(DocPreview.pageCount)
            }
            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                visible: pageImg.status === Image.Loading
                text: qsTr("Loading page %1…").arg(win.page)
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
            TapHandler {
                acceptedButtons: Qt.RightButton | Qt.MiddleButton
                onTapped: (eventPoint, button) =>
                    win.openMenu(eventPoint.position.x,
                                 eventPoint.position.y)
            }
            TapHandler {
                acceptedButtons: Qt.LeftButton
                onDoubleTapped: win.zoomPercent > 100
                    ? win.zoomFit() : win.zoomBy(2)
            }
            WheelHandler {
                acceptedModifiers: Qt.ControlModifier
                onWheel: event => win.zoomBy(
                    event.angleDelta.y > 0 ? 1 : -1)
            }
        }
        GlassScrollBar {
            target: pdfFlick; visible: pdfFlick.visible
            anchors.right: parent.right
            anchors.top: parent.top; anchors.bottom: parent.bottom
        }
        // Image: capped decode, zoom/pan, animated frames play.
        Flickable {
            id: imgFlick
            anchors.fill: parent; clip: true
            visible: DocPreview.ok && win.isImage && !win.hasError
            contentWidth: Math.max(width, docImg.width + 48)
            contentHeight: Math.max(height, docImg.height + 48)
            Loader {
                id: docImg
                readonly property int status: item ? item.status
                                                   : Image.Null
                sourceComponent: DocPreview.path.toLowerCase()
                        .endsWith(".gif") ? animImg : stillImg
                width: Math.max(0, imgFlick.width - 48)
                       * win.imageZoom
                height: item && item.implicitHeight > 0
                    ? width * item.implicitHeight
                          / Math.max(1, item.implicitWidth) : 0
                x: Math.max(24, (imgFlick.width - width) / 2)
                y: Math.max(24, (imgFlick.height - height) / 2)
                Accessible.role: Accessible.Graphic
                Accessible.name: DocPreview.fileName
            }
            Component {
                id: stillImg
                Image {
                    anchors.fill: parent
                    source: imgFlick.visible
                        ? DocPreview.fileUrl()
                          + "?rev=" + win.imageRev : ""
                    asynchronous: true; cache: false
                    fillMode: Image.PreserveAspectFit
                    sourceSize.width: 2400
                    sourceSize.height: 1800
                }
            }
            Component {
                id: animImg
                AnimatedImage {
                    anchors.fill: parent
                    source: imgFlick.visible
                        ? DocPreview.fileUrl()
                          + "?rev=" + win.imageRev : ""
                    asynchronous: true; cache: false
                    fillMode: Image.PreserveAspectFit
                }
            }
            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                visible: docImg.status === Image.Loading
                text: qsTr("Loading image…")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
            GlassPanel {
                anchors.centerIn: parent
                visible: docImg.status === Image.Error
                width: Math.min(parent.width - 80, 520)
                height: imgErrCol.implicitHeight + 40
                radius: Theme.radiusPanel
                Column {
                    id: imgErrCol
                    anchors.centerIn: parent
                    width: parent.width - 48; spacing: 8
                    Text {
                        textFormat: Text.PlainText
                        text: qsTr("Could not display “%1”")
                                  .arg(DocPreview.fileName)
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.title3
                        font.weight: Font.DemiBold
                        wrapMode: Text.WordWrap
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        Accessible.role: Accessible.StaticText
                        Accessible.name: text
                    }
                    GlassButton {
                        label: qsTr("Close"); primary: true
                        anchors.horizontalCenter:
                            parent.horizontalCenter
                        onClicked: win.close()
                    }
                }
            }
            TapHandler {
                acceptedButtons: Qt.RightButton | Qt.MiddleButton
                onTapped: (eventPoint, button) =>
                    win.openMenu(eventPoint.position.x,
                                 eventPoint.position.y)
            }
            TapHandler {
                acceptedButtons: Qt.LeftButton
                onDoubleTapped: win.imageZoom > 1
                    ? win.zoomFit() : win.zoomBy(2)
            }
            WheelHandler {
                acceptedModifiers: Qt.ControlModifier
                onWheel: event => win.zoomBy(
                    event.angleDelta.y > 0 ? 1 : -1)
            }
        }
        GlassScrollBar {
            target: imgFlick; visible: imgFlick.visible
            anchors.right: parent.right
            anchors.top: parent.top; anchors.bottom: parent.bottom
        }
        // Reading view: virtualised rows (long books do not
        // build thousands of items), selectable plain text,
        // tab rows keep columns and scroll horizontally.
        ListView {
            id: reader
            anchors.fill: parent; clip: true
            visible: DocPreview.ok && !win.isPdf && !win.isImage
                     && !win.hasError
            model: win.readerRows
            contentWidth: Math.max(width, win._maxTabWidth + 64)
            flickableDirection: Flickable.AutoFlickDirection
            spacing: 6
            topMargin: 20; bottomMargin: 28
            onContentYChanged: win.saveState()
            header: Column {
                width: reader.width; spacing: 6
                Text {
                    textFormat: Text.PlainText
                    visible: DocPreview.truncated
                    text: qsTr("Showing part of this document — "
                               + "it is larger than the viewer "
                               + "loads at once.")
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.subhead
                    wrapMode: Text.WordWrap
                    width: Math.min(720, reader.width - 64)
                    x: Math.max(32, (reader.width - 720) / 2)
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
            }
            delegate: Item {
                id: rowItem
                required property var modelData
                width: reader.contentWidth
                height: rowText.implicitHeight
                    + (modelData.heading ? 10 : 0)
                TextEdit {
                    id: rowText
                    x: Math.max(32, (reader.width - 720) / 2)
                    y: rowItem.modelData.heading ? 10 : 0
                    width: rowItem.modelData.tabRow
                        ? implicitWidth
                        : Math.min(720, reader.width - 64)
                    textFormat: Text.PlainText
                    text: rowItem.modelData.text
                    readOnly: true; selectByMouse: true
                    persistentSelection: true
                    color: Theme.text
                    font.family: rowItem.modelData.tabRow
                        ? Theme.monoFont : Theme.font
                    font.pixelSize: rowItem.modelData.heading
                        ? Theme.title3 : Theme.callout + 1
                    font.weight: rowItem.modelData.heading
                        ? Font.DemiBold : Font.Normal
                    wrapMode: rowItem.modelData.tabRow
                        ? TextEdit.NoWrap : TextEdit.WordWrap
                    onActiveFocusChanged:
                        win._editing = activeFocus
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
            }
            TapHandler {
                acceptedButtons: Qt.RightButton | Qt.MiddleButton
                onTapped: (eventPoint, button) =>
                    win.openMenu(eventPoint.position.x,
                                 eventPoint.position.y)
            }
        }
        GlassScrollBar {
            target: reader; visible: reader.visible
            anchors.right: parent.right
            anchors.top: parent.top; anchors.bottom: parent.bottom
        }
        EmptyState {
            anchors.centerIn: parent
            visible: reader.visible && win.readerRows.length === 0
            title: qsTr("Nothing to show")
            detail: qsTr("This document has no readable text.")
            Accessible.role: Accessible.StaticText
            Accessible.name: title + ". " + detail
        }
    }
    function openMenu(x, y) {
        var items = []
        if (win.isPdf || win.isImage) {
            items.push({ label: qsTr("Zoom In"), id: "zin",
                         shortcut: "Ctrl++" })
            items.push({ label: qsTr("Zoom Out"), id: "zout",
                         shortcut: "Ctrl+-" })
            items.push({ label: qsTr("Actual Size"), id: "fit",
                         shortcut: "Ctrl+0" })
            items.push({ separator: true })
        }
        items.push({ label: qsTr("Copy Path"), id: "copypath" })
        items.push({ separator: true })
        items.push({ label: qsTr("Close"), id: "close",
                     shortcut: "Esc" })
        ctxMenu.model = items
        ctxMenu.openAt(x, y + Theme.toolbarHeight)
    }
    GlassContextMenu {
        id: ctxMenu
        anchors.fill: parent
        onTriggered: (index, id) => {
            if (id === "zin") win.zoomBy(1)
            else if (id === "zout") win.zoomBy(-1)
            else if (id === "fit") win.zoomFit()
            else if (id === "copypath")
                DocPreview.copyText(DocPreview.path)
            else if (id === "close") win.close()
        }
    }
}
