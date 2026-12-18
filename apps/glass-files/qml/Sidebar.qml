pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassFiles
// Finder sidebar: floating glass pane (inset by the caller), quiet
// section headers, 30px icon+label rows, selection pill. Real targets
// via QStandardPaths (missing = exact error from the backend).
GlassSidebar {
    id: root
    component Section: Text {
        color: Theme.muted; font.family: Theme.font
        font.pixelSize: Theme.subhead; font.weight: Font.DemiBold
        topPadding: 14; bottomPadding: 4; leftPadding: 10
    }
    Flickable { anchors.fill: parent; clip: true
        contentHeight: col.implicitHeight + 64
        Column { id: col; anchors.left: parent.left; anchors.right: parent.right
            anchors.leftMargin: 8; anchors.rightMargin: 8
            y: 44; spacing: 1
            Section { text: qsTr("Favourites"); topPadding: 2 }
            SidebarItem { height: 26; label: qsTr("Recents"); icon: "clock"
                selected: Files.specialMode === "recents"
                onClicked: Files.showRecents() }
            SidebarItem { height: 26; label: qsTr("Home"); icon: "home"
                selected: Files.tagFilter.length === 0 && Files.specialMode.length === 0
                          && Files.path === Files.standardPath("home")
                onClicked: Files.navigateStandard("home") }
            SidebarItem { height: 26; label: qsTr("Applications"); icon: "grid"
                selected: Files.tagFilter.length === 0 && Files.specialMode.length === 0
                          && Files.path === Files.standardPath("applications")
                onClicked: Files.navigateStandard("applications") }
            SidebarItem { height: 26; label: qsTr("Desktop"); icon: "display"
                selected: Files.tagFilter.length === 0 && Files.specialMode.length === 0
                          && Files.path === Files.standardPath("desktop")
                onClicked: Files.navigateStandard("desktop") }
            SidebarItem { height: 26; label: qsTr("Documents"); icon: "file"
                selected: Files.tagFilter.length === 0 && Files.specialMode.length === 0
                          && Files.path === Files.standardPath("documents")
                onClicked: Files.navigateStandard("documents") }
            SidebarItem { height: 26; label: qsTr("Downloads"); icon: "download"
                selected: Files.tagFilter.length === 0 && Files.specialMode.length === 0
                          && Files.path === Files.standardPath("downloads")
                onClicked: Files.navigateStandard("downloads") }
            SidebarItem { height: 26; label: qsTr("Pictures"); icon: "gallery"
                selected: Files.tagFilter.length === 0 && Files.specialMode.length === 0
                          && Files.path === Files.standardPath("pictures")
                onClicked: Files.navigateStandard("pictures") }
            SidebarItem { height: 26; label: qsTr("Music"); icon: "music"
                selected: Files.tagFilter.length === 0 && Files.specialMode.length === 0
                          && Files.path === Files.standardPath("music")
                onClicked: Files.navigateStandard("music") }
            SidebarItem { height: 26; label: qsTr("Movies"); icon: "play"
                selected: Files.tagFilter.length === 0 && Files.specialMode.length === 0
                          && Files.path === Files.standardPath("movies")
                onClicked: Files.navigateStandard("movies") }
            Section { text: qsTr("Locations") }
            SidebarItem { height: 26; label: qsTr("Computer"); icon: "disk"
                selected: Files.tagFilter.length === 0 && Files.specialMode.length === 0
                          && Files.path === "/"
                onClicked: Files.navigateStandard("computer") }
            SidebarItem { height: 26; label: qsTr("Trash"); icon: "trash"
                selected: Files.tagFilter.length === 0 && Files.specialMode.length === 0
                          && Files.path === Files.standardPath("trash")
                onClicked: Files.navigateStandard("trash") }
            Repeater { model: (Files.path, Files.volumes())
                delegate: Rectangle { id: volItem
                    required property var modelData
                    width: parent ? parent.width : 200; height: 26; radius: 8
                    color: Files.path === volItem.modelData.mount
                           ? Theme.sidebarSelection
                           : (volArea.containsMouse ? Theme.hover : "transparent")
                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    GlassIcon { anchors.left: parent.left; anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        name: "disk"; width: 15; height: 15; color: Theme.accent }
                    Text { anchors.left: parent.left; anchors.leftMargin: 32
                        anchors.right: ejectBtn.left; anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: volItem.modelData.name + "  ·  "
                              + volItem.modelData.avail + qsTr(" free")
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    GlassIcon { id: ejectBtn; visible: volItem.modelData.ejectable
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        name: "expand"; width: 12; height: 12; color: Theme.muted
                        MouseArea { anchors.fill: parent; anchors.margins: -6
                            onClicked: Files.ejectVolume(volItem.modelData.device) } }
                    MouseArea { id: volArea; anchors.fill: parent; z: -1
                        hoverEnabled: true
                        onClicked: Files.navigate(volItem.modelData.mount) }
                    Accessible.role: Accessible.ListItem
                    Accessible.name: volItem.modelData.name } }
            Section { text: qsTr("Tags") }
            Repeater { model: Files.allTags
                delegate: Rectangle { id: tagItem
                    required property string modelData
                    width: parent ? parent.width : 200; height: 26
                    radius: 8
                    color: Files.tagFilter === tagItem.modelData
                           ? Theme.sidebarSelection
                           : (tagArea.containsMouse ? Theme.hover : "transparent")
                    TagDots { anchors.left: parent.left; anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        tags: [tagItem.modelData] }
                    Text { anchors.left: parent.left; anchors.leftMargin: 32
                        anchors.verticalCenter: parent.verticalCenter
                        text: tagItem.modelData
                        color: Files.tagFilter === tagItem.modelData
                               ? Theme.accent : Theme.text
                        font.family: Theme.font; font.pixelSize: Theme.fontSize
                        font.weight: Files.tagFilter === tagItem.modelData
                                     ? Font.DemiBold : Font.Normal }
                    MouseArea { id: tagArea; anchors.fill: parent; hoverEnabled: true
                        onClicked: Files.showTag(tagItem.modelData) }
                    Accessible.role: Accessible.ListItem
                    Accessible.name: tagItem.modelData } }
            Text { visible: Files.allTags.length === 0
                text: qsTr("No tags yet. Select a file and add one in the inspector.")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead
                wrapMode: Text.WordWrap; width: parent.width - 8
                leftPadding: 10; topPadding: 2; lineHeight: 1.3 }
        }
    }
}
