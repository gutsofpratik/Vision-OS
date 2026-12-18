import QtQuick
import GlassUI
// Honest placeholder: names what is missing instead of showing fake
// toggles. Users/Privacy land when their backends exist.
Item {
    id: root
    property string pane: ""
    property string detail: qsTr("This isn't available yet.")
    EmptyState { anchors.centerIn: parent
        icon: root.pane === "Users" ? "users"
            : root.pane === "Privacy" ? "privacy" : "gear"
        title: root.pane; detail: root.detail }
}
