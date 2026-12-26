import QtQuick
import GlassUI
// Spring-loading countdown: a 3px accent bar along the foot of
// the hovered folder filling over the spring delay, so the
// coming open is visible before it happens. Only the surface
// that armed the loader lights (loader.pendingSurface), and the
// fill starts from the loader's elapsed fraction, so a delegate
// created/recycled mid-arm never paints a full bar early.
// Informational, not decorative: under Reduce Motion it steps
// in quarters instead of gliding; Increase Contrast thickens
// and outlines it; Reduce Transparency/IC get a solid track.
// Completion flashes full briefly; cancel clears instantly.
// batch727: Testing batch724 F1-F10.
// Pointer-transparent and never focusable (no Tab stops).
Item {
    id: root
    property var loader: null
    // Identity of the arming DropArea/delegate at this site.
    property var surface: null
    property string label: ""
    property bool paneActive: true
    readonly property bool active: loader !== null
        && loader.isPendingSurface(surface)
    readonly property bool completed: loader !== null
        && loader.isCompletedSurface(surface)
    property real fraction: 0
    height: Theme.increaseContrast ? 5 : 3
    // Fill grows from the leading edge in RTL too.
    // (layoutDirection exists at runtime; qmllint 6.4 misses it.)
    LayoutMirroring.enabled:
        Qt.application.layoutDirection === Qt.RightToLeft // qmllint disable missing-property
    Accessible.role: Accessible.ProgressBar
    Accessible.name: (active || completed) && label.length > 0
        ? qsTr("%1 opens soon").arg(label) : ""
    Accessible.description: active
        ? qsTr("Spring-loading. Space opens now, Escape cancels.")
        : ""
    function clamp01(v) { return Math.max(0, Math.min(1, v)) }
    function sync() {
        fillAnim.stop(); stepTimer.stop()
        if (completed) { fraction = 1; return }
        if (!active || !loader) { fraction = 0; return }
        const elapsed = clamp01(loader.elapsedFraction())
        if (Theme.reduceMotion) {
            fraction = Math.floor(elapsed * 4) / 4
            stepTimer.interval = Math.max(50,
                loader.effectiveDelayMs / 4)
            stepTimer.start()
        } else {
            fraction = elapsed
            fillAnim.from = elapsed; fillAnim.to = 1
            fillAnim.duration = Math.max(0, loader.remainingMs())
            if (fillAnim.duration > 0) fillAnim.start()
            else fraction = 1
        }
    }
    onActiveChanged: sync()
    onCompletedChanged: sync()
    onLoaderChanged: sync()
    Component.onCompleted: sync()
    Connections {
        target: Theme
        function onReduceMotionChanged() { root.sync() }
    }
    NumberAnimation { id: fillAnim; target: root
        property: "fraction"; easing.type: Easing.Linear }
    Timer { id: stepTimer; repeat: true
        onTriggered: if (root.active && root.loader)
            root.fraction = Math.floor(
                root.clamp01(root.loader.elapsedFraction()) * 4) / 4 }
    // Faint full-width track: total extent stays readable on
    // selection/sidebar/Clear surfaces the accent fill alone
    // would wash into; solid under Reduce Transparency/IC.
    Rectangle { objectName: "springTrack"
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                height: parent.height
                width: Math.max(0, parent.width)
                radius: Math.min(height / 2, width / 2)
                color: Theme.solidGlass ? Theme.separator
                                        : Theme.hairline
                visible: (root.active || root.completed)
                         && width > 0 }
    Rectangle { objectName: "springFill"
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                height: parent.height
                width: Math.max(0, parent.width)
                       * root.clamp01(root.fraction)
                radius: Math.min(height / 2, width / 2)
                color: root.paneActive ? Theme.accentText
                                       : Theme.muted
                border.width: Theme.increaseContrast ? 1 : 0
                border.color: Theme.text
                visible: width > 0 }
}
