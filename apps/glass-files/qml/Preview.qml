import QtQuick
import QtQuick.Window
import GlassUI
// System document viewer window (glass-preview). Not an app:
// it exists only while a document is open, reached through
// the NoDisplay org.glassos.Preview handler (Files double-
// click / Quick Look Open / xdg-open defaults). PDF pages are
// real Poppler renders; Office/ODF/EPUB show the labelled
// reading view from DocView -- never a fake layout.
GlassWindow {
    id: win
    width: 880; height: 640
    minimumWidth: 560; minimumHeight: 420
    visible: true
    title: DocPreview.fileName || qsTr("Preview")
    appId: "org.glassos.Preview"; appName: qsTr("Preview")
    color: "transparent"
    property int page: 1
    property int dpi: 150
    property string pageUrl: ""
    property string pageError: ""
    function showPage(p) {
        if (DocPreview.kind !== "pdf") return
        page = Math.max(1, Math.min(DocPreview.pageCount, p))
        var url = DocPreview.renderPage(page, dpi)
        pageUrl = url
        pageError = url.length > 0 ? "" : DocPreview.pageError()
    }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        showPage(1)
        content.forceActiveFocus()
    }
    Connections {
        target: Prefs
        function onDarkChanged() { Theme.dark = Prefs.dark }
        function onAccentChanged() { Theme.accent = Prefs.accent }
    }
    // Toolbar row under the traffic lights: title, honest-scope
    // note, PDF page controls.
    GlassToolbar {
        anchors.left: parent.left; anchors.right: parent.right
        anchors.top: parent.top; height: Theme.toolbarHeight; z: 2
        TrafficLights { anchors.left: parent.left
                        anchors.leftMargin: 20
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Column {
            anchors.left: parent.left; anchors.leftMargin: 84
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 84 - controls.width - 24
            spacing: 1
            Text {
                text: DocPreview.title || DocPreview.fileName
                color: Theme.text; font.family: Theme.font
                font.pixelSize: Theme.title3
                font.weight: Font.DemiBold
                elide: Text.ElideMiddle; width: parent.width
            }
            Text {
                text: DocPreview.note
                visible: text.length > 0
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead
                elide: Text.ElideRight; width: parent.width
            }
        }
        Row {
            id: controls
            // 48: clear of GlassWindow's tile button (top-right)
            anchors.right: parent.right; anchors.rightMargin: 48
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            visible: DocPreview.ok && DocPreview.kind === "pdf"
            GlassButton {
                label: qsTr("‹"); small: true
                enabled: win.page > 1
                onClicked: win.showPage(win.page - 1)
            }
            Text {
                text: qsTr("%1 of %2").arg(win.page)
                          .arg(DocPreview.pageCount)
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout
                anchors.verticalCenter: parent.verticalCenter
            }
            GlassButton {
                label: qsTr("›"); small: true
                enabled: win.page < DocPreview.pageCount
                onClicked: win.showPage(win.page + 1)
            }
            GlassButton {
                label: qsTr("−"); small: true
                enabled: win.dpi > 72
                onClicked: { win.dpi = Math.max(72, win.dpi - 36)
                             win.showPage(win.page) }
            }
            GlassButton {
                label: qsTr("+"); small: true
                enabled: win.dpi < 300
                onClicked: { win.dpi = Math.min(300, win.dpi + 36)
                             win.showPage(win.page) }
            }
        }
    }
    Item {
        id: content
        anchors.fill: parent
        anchors.topMargin: Theme.toolbarHeight
        focus: true
        Keys.onLeftPressed: win.showPage(win.page - 1)
        Keys.onRightPressed: win.showPage(win.page + 1)
        Keys.onEscapePressed: win.close()
        // Error card: malformed/unsupported is a state, not a crash.
        GlassPanel {
            anchors.centerIn: parent
            visible: !DocPreview.ok || win.pageError.length > 0
            width: Math.min(parent.width - 80, 520)
            height: errCol.implicitHeight + 40
            radius: Theme.radiusPanel; color: Theme.panelColor
            Column {
                id: errCol
                anchors.centerIn: parent
                width: parent.width - 48; spacing: 8
                Text {
                    text: qsTr("Could not open “%1”")
                              .arg(DocPreview.fileName)
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.title3
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap; width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                }
                Text {
                    text: win.pageError.length > 0
                              ? win.pageError : DocPreview.error
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.callout
                    wrapMode: Text.WordWrap; width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                }
                GlassButton {
                    label: qsTr("Close"); primary: true
                    anchors.horizontalCenter: parent.horizontalCenter
                    onClicked: win.close()
                }
            }
        }
        // PDF: real rendered page, fit-width, scrolls when zoomed.
        Flickable {
            anchors.fill: parent; clip: true
            visible: DocPreview.ok && DocPreview.kind === "pdf"
                     && win.pageError.length === 0
            contentWidth: Math.max(width, pageImg.width)
            contentHeight: Math.max(height, pageImg.height)
            Image {
                id: pageImg
                source: win.pageUrl
                asynchronous: true; cache: false
                fillMode: Image.PreserveAspectFit
                width: Math.min(win.width - 48,
                                implicitWidth * win.dpi / 150)
                height: implicitHeight > 0
                    ? width * implicitHeight
                          / Math.max(1, implicitWidth) : 0
                x: Math.max(24, (win.width - width) / 2)
                y: 16
            }
        }
        // Image: capped decode, same discipline as Quick Look.
        Image {
            anchors.fill: parent; anchors.margins: 24
            visible: DocPreview.ok && DocPreview.kind === "image"
            source: visible ? DocPreview.fileUrl() : ""
            asynchronous: true; cache: false
            fillMode: Image.PreserveAspectFit
            sourceSize.width: 2400; sourceSize.height: 1800
        }
        // Reading view: sections (slides/sheets/chapters/
        // headings) with paragraph/bullet/table-row lines.
        // Tab-joined rows render in mono so columns stay legible.
        Flickable {
            id: reader
            anchors.fill: parent; clip: true
            visible: DocPreview.ok && DocPreview.kind !== "pdf"
                     && DocPreview.kind !== "image"
            contentHeight: readerCol.implicitHeight + 48
            Column {
                id: readerCol
                x: Math.max(32, (reader.width - 720) / 2)
                y: 20
                width: Math.min(720, reader.width - 64)
                spacing: 14
                Repeater {
                    model: DocPreview.sections
                    Column {
                        required property var modelData
                        width: readerCol.width; spacing: 6
                        Text {
                            text: modelData.heading
                            visible: text.length > 0
                            color: Theme.text
                            font.family: Theme.font
                            font.pixelSize: Theme.title3
                            font.weight: Font.DemiBold
                            wrapMode: Text.WordWrap
                            width: parent.width
                            topPadding: 10
                        }
                        Repeater {
                            model: modelData.lines
                            Text {
                                required property var modelData
                                text: modelData
                                color: Theme.text
                                font.family: text.indexOf("\t") >= 0
                                    ? Theme.monoFont : Theme.font
                                font.pixelSize: Theme.callout + 1
                                wrapMode: Text.WordWrap
                                width: readerCol.width
                            }
                        }
                    }
                }
                Text {
                    visible: DocPreview.truncated
                    text: qsTr("Showing part of this document — "
                               + "it is larger than the viewer "
                               + "loads at once.")
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.subhead
                    wrapMode: Text.WordWrap
                    width: readerCol.width
                }
            }
        }
    }
}
