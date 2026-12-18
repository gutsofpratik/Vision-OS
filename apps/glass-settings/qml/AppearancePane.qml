pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassSettings
// Appearance + Accessibility panes (one file, `section` picks which):
// writes GlassPreferences (persisted) and repaints this window live
// via Theme. Preview cards read like System Settings: pick the
// picture, not a segmented control.
Flickable {
    id: root
    property string section: "Appearance"
    QtObject { id: aprefs
        property string category: "glass-settings-appearance"
        property string mode: "dark"        // auto | light | dark
        property string iconStyle: "Default"
        property string folderColour: "#0a84ff"
        property string sidebarSize: "Medium"
        property bool windowTint: true
        property string scrollBars: "Automatic"
        property bool voiceOver: false
        property bool zoom: false
        property bool captions: false
        property bool stickyKeys: false
        property bool slowKeys: false
        property bool voiceControl: false
        property bool _loaded: false
        Component.onCompleted: {
            mode = Backend.prefGet(category, "mode", mode)
            iconStyle = Backend.prefGet(category, "iconStyle", iconStyle)
            folderColour = Backend.prefGet(category, "folderColour", folderColour)
            sidebarSize = Backend.prefGet(category, "sidebarSize", sidebarSize)
            windowTint = Backend.prefGet(category, "windowTint", windowTint)
            scrollBars = Backend.prefGet(category, "scrollBars", scrollBars)
            voiceOver = Backend.prefGet(category, "voiceOver", voiceOver)
            zoom = Backend.prefGet(category, "zoom", zoom)
            captions = Backend.prefGet(category, "captions", captions)
            stickyKeys = Backend.prefGet(category, "stickyKeys", stickyKeys)
            slowKeys = Backend.prefGet(category, "slowKeys", slowKeys)
            voiceControl = Backend.prefGet(category, "voiceControl", voiceControl)
            _loaded = true }
        onModeChanged: if (_loaded) Backend.prefSet(category, "mode", mode)
        onIconStyleChanged: if (_loaded) Backend.prefSet(category, "iconStyle", iconStyle)
        onFolderColourChanged: if (_loaded) Backend.prefSet(category, "folderColour", folderColour)
        onSidebarSizeChanged: if (_loaded) Backend.prefSet(category, "sidebarSize", sidebarSize)
        onWindowTintChanged: if (_loaded) Backend.prefSet(category, "windowTint", windowTint)
        onScrollBarsChanged: if (_loaded) Backend.prefSet(category, "scrollBars", scrollBars)
        onVoiceOverChanged: if (_loaded) Backend.prefSet(category, "voiceOver", voiceOver)
        onZoomChanged: if (_loaded) Backend.prefSet(category, "zoom", zoom)
        onCaptionsChanged: if (_loaded) Backend.prefSet(category, "captions", captions)
        onStickyKeysChanged: if (_loaded) Backend.prefSet(category, "stickyKeys", stickyKeys)
        onSlowKeysChanged: if (_loaded) Backend.prefSet(category, "slowKeys", slowKeys)
        onVoiceControlChanged: if (_loaded) Backend.prefSet(category, "voiceControl", voiceControl)
    }
    function applyMode(m) {
        aprefs.mode = m
        var dark = m === "dark"
            || (m === "auto" && (new Date().getHours() < 7
                                 || new Date().getHours() >= 19))
        Prefs.dark = dark; Theme.dark = dark
    }
    contentHeight: col.implicitHeight + 48; clip: true
    boundsBehavior: Flickable.StopAtBounds

    component PreviewCard: Column {
        id: card
        property string label: ""
        property bool darkPreview: true
        property bool selected: false
        signal picked()
        spacing: 7
        Rectangle {
            width: 168; height: 108; radius: 12; clip: true
            color: card.darkPreview ? "#1d1d24" : "#f4f4f7"
            border.color: card.selected ? Theme.accent : Theme.hairline
            border.width: card.selected ? 2 : 1
            // Mini window: sidebar strip, title bar, grouped rows.
            Rectangle { x: 10; y: 10; width: 44; height: 88; radius: 8
                color: card.darkPreview ? Qt.rgba(1,1,1,0.10) : Qt.rgba(0,0,0,0.06)
                Column { x: 7; y: 9; spacing: 6
                    Repeater { model: 4
                        Rectangle { required property int index
                            width: 30; height: 7; radius: 3.5
                            color: index === 0 ? Theme.accent
                                 : (card.darkPreview ? Qt.rgba(1,1,1,0.28)
                                                     : Qt.rgba(0,0,0,0.18)) } } } }
            Column { x: 66; y: 14; spacing: 7
                Rectangle { width: 62; height: 10; radius: 5
                    color: card.darkPreview ? Qt.rgba(1,1,1,0.75) : Qt.rgba(0,0,0,0.65) }
                Repeater { model: 3
                    Rectangle { width: 88; height: 16; radius: 5
                        color: card.darkPreview ? Qt.rgba(1,1,1,0.09) : "white"
                        border.color: card.darkPreview ? Qt.rgba(1,1,1,0.10)
                                                       : Qt.rgba(0,0,0,0.07)
                        border.width: 1 } } }
            MouseArea { anchors.fill: parent; onClicked: card.picked() }
        }
        Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 5
            Rectangle { width: 15; height: 15; radius: 7.5
                anchors.verticalCenter: parent.verticalCenter
                color: card.selected ? Theme.accent : "transparent"
                border.color: card.selected ? Theme.accent : Theme.muted
                border.width: 1
                GlassIcon { visible: card.selected; anchors.centerIn: parent
                    name: "check"; width: 10; height: 10; color: "white" } }
            Text { text: card.label; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   font.weight: card.selected ? Font.DemiBold : Font.Normal } }
    }

    Column { id: col; anchors.left: parent.left; anchors.right: parent.right
             anchors.leftMargin: 28; anchors.rightMargin: 28
             y: 6; spacing: 22
        // --- Appearance ---------------------------------------------
        Column { visible: root.section !== "Accessibility"
                 width: parent.width; spacing: 22
            Row { spacing: 18
                PreviewCard { label: qsTr("Auto"); darkPreview: true
                    selected: aprefs.mode === "auto"
                    onPicked: root.applyMode("auto") }
                PreviewCard { label: qsTr("Light"); darkPreview: false
                    selected: aprefs.mode === "light"
                    onPicked: root.applyMode("light") }
                PreviewCard { label: qsTr("Dark"); darkPreview: true
                    selected: aprefs.mode === "dark"
                    onPicked: root.applyMode("dark") } }
            GroupedSection { title: qsTr("Colour")
                SettingsRow { label: qsTr("Accent colour")
                    detail: qsTr("Blue is the Glass default"); last: true
                    Row { spacing: 9
                        Repeater { model: ["#0a84ff", "#7d5cff", "#e5484d", "#46b96a", "#e8b93e", "#ff8a3d"]
                            delegate: Rectangle { id: swatch
                                required property string modelData
                                width: 24; height: 24; radius: 12
                                color: swatch.modelData
                                border.color: Theme.accent === swatch.modelData
                                              ? Theme.text : Theme.hairline
                                border.width: Theme.accent === swatch.modelData ? 2 : 1
                                GlassIcon { visible: Theme.accent === swatch.modelData
                                    anchors.centerIn: parent; name: "check"
                                    width: 12; height: 12; color: "white" }
                                MouseArea { anchors.fill: parent
                                    onClicked: { Prefs.accent = swatch.modelData
                                                 Theme.accent = swatch.modelData } } } } } } }
            GroupedSection { title: qsTr("Liquid Glass")
                SettingsRow { label: qsTr("Glass style")
                    detail: Prefs.glassAlpha < 0.4 ? qsTr("Clear")
                          : Prefs.glassAlpha > 0.65 ? qsTr("Tinted")
                          : qsTr("Between Clear and Tinted")
                    GlassSegmented {
                        options: [{ label: qsTr("Clear"), value: "clear" },
                                  { label: qsTr("Tinted"), value: "tinted" }]
                        value: Prefs.glassAlpha < 0.4 ? "clear"
                             : Prefs.glassAlpha > 0.65 ? "tinted" : ""
                        onChanged: v => { Prefs.glassAlpha = v === "clear" ? 0.2 : 0.78
                                          Theme.glassAlpha = Prefs.glassAlpha } } }
                SettingsRow { label: qsTr("Glass strength")
                    detail: qsTr("How much wallpaper shows through"); last: true
                    GlassSlider { from: 0.1; to: 0.9; value: Prefs.glassAlpha
                        onMoved: v => { Prefs.glassAlpha = v; Theme.glassAlpha = v } } } }
            GroupedSection { title: qsTr("Icons & Widgets")
                SettingsRow { label: qsTr("Icon and widget style")
                    detail: qsTr("Saved preference; icon theme integration pending")
                    GlassSegmented {
                        options: [{ label: qsTr("Default"), value: "Default" },
                                  { label: qsTr("Dark"), value: "Dark" },
                                  { label: qsTr("Clear"), value: "Clear" },
                                  { label: qsTr("Tinted"), value: "Tinted" }]
                        value: aprefs.iconStyle
                        onChanged: v => aprefs.iconStyle = v } }
                SettingsRow { label: qsTr("Folder colour"); last: true
                    Row { spacing: 9
                        Repeater { model: ["#0a84ff", "#30b0c7", "#46b96a",
                                           "#e8b93e", "#e5484d", "#8e8e93"]
                            delegate: Rectangle { id: fswatch
                                required property string modelData
                                width: 24; height: 24; radius: 7
                                color: fswatch.modelData
                                border.color: aprefs.folderColour === fswatch.modelData
                                              ? Theme.text : Theme.hairline
                                border.width: aprefs.folderColour === fswatch.modelData ? 2 : 1
                                MouseArea { anchors.fill: parent
                                    onClicked: aprefs.folderColour = fswatch.modelData } } } } } }
            GroupedSection { title: qsTr("Windows")
                SettingsRow { label: qsTr("Sidebar icon size")
                    GlassSegmented {
                        options: [{ label: qsTr("Small"), value: "Small" },
                                  { label: qsTr("Medium"), value: "Medium" },
                                  { label: qsTr("Large"), value: "Large" }]
                        value: aprefs.sidebarSize
                        onChanged: v => aprefs.sidebarSize = v } }
                SettingsRow { label: qsTr("Tint windows with wallpaper colour")
                    GlassToggle { on: aprefs.windowTint
                        onToggled: v => aprefs.windowTint = v } }
                SettingsRow { label: qsTr("Show scroll bars"); last: true
                    GlassSegmented {
                        options: [{ label: qsTr("Automatic"), value: "Automatic" },
                                  { label: qsTr("When scrolling"), value: "Scrolling" },
                                  { label: qsTr("Always"), value: "Always" }]
                        value: aprefs.scrollBars
                        onChanged: v => aprefs.scrollBars = v } } } }
        // --- Accessibility ------------------------------------------
        Column { visible: root.section === "Accessibility"
                 width: parent.width; spacing: 22
            GroupedSection { title: qsTr("Vision")
                SettingsRow { label: qsTr("Reduce Transparency")
                    detail: qsTr("Frostier, more solid panels")
                    GlassToggle { on: Prefs.reduceTransparency
                        onToggled: v => { Prefs.reduceTransparency = v
                                          Theme.reduceTransparency = v } } }
                SettingsRow { label: qsTr("Zoom")
                    detail: qsTr("Saved preference; magnifier integration pending")
                    GlassToggle { on: aprefs.zoom
                        onToggled: v => aprefs.zoom = v } }
                SettingsRow { label: qsTr("Screen reader")
                    detail: qsTr("Saved preference; Orca integration pending")
                    last: true
                    GlassToggle { on: aprefs.voiceOver
                        onToggled: v => aprefs.voiceOver = v } } }
            GroupedSection { title: qsTr("Hearing")
                SettingsRow { label: qsTr("Captions")
                    detail: qsTr("Saved preference")
                    last: true
                    GlassToggle { on: aprefs.captions
                        onToggled: v => aprefs.captions = v } } }
            GroupedSection { title: qsTr("Motor")
                SettingsRow { label: qsTr("Reduce Motion")
                    detail: qsTr("Calmer, shorter animations")
                    GlassToggle { on: Prefs.reduceMotion
                        onToggled: v => { Prefs.reduceMotion = v
                                          Theme.reduceMotion = v } } }
                SettingsRow { label: qsTr("Sticky Keys")
                    GlassToggle { on: aprefs.stickyKeys
                        onToggled: v => aprefs.stickyKeys = v } }
                SettingsRow { label: qsTr("Slow Keys"); last: true
                    GlassToggle { on: aprefs.slowKeys
                        onToggled: v => aprefs.slowKeys = v } } }
            GroupedSection { title: qsTr("Speech")
                SettingsRow { label: qsTr("Voice Control")
                    detail: qsTr("Saved preference; speech backend pending")
                    last: true
                    GlassToggle { on: aprefs.voiceControl
                        onToggled: v => aprefs.voiceControl = v } } }
            GroupedSection { title: qsTr("General")
                SettingsRow { label: qsTr("Keyboard shortcuts")
                    detail: qsTr("Full keyboard access in every app")
                    last: true } } }
        Text { text: qsTr("Changes save immediately.")
               color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.subhead
               wrapMode: Text.WordWrap; width: parent.width } }
}
