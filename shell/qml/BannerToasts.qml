// NO pragma ComponentBehavior: Bound here (hover segfault class,
// GlassSegmented Dec 20; Search click crashed whole shell in VMware).
import QtQuick
import QtQuick.Window
import GlassShell
// Banner toasts, top-right under the menu bar. Critically damped
// spring entry (no bounce, interruptible), auto-expire per sender.
// Clicking the card body invokes the sender's default action (opens
// the app); only a notification with no default action opens the
// centre instead. Focus mode suppresses non-critical banners in the
// C++ store, so anything here is allowed to show. Hidden while locked.
//
// No layout jump: Notifications.banners is a fresh QVariantList on
// every change, and feeding it straight to a Repeater recreates every
// delegate -- existing banners re-enter and the stack snaps. Instead
// the banners are diffed by id into a stable ListModel and shown in a
// ListView with add/remove/displaced transitions, so a new banner
// slides in while the others spring down, and expiry/close springs
// the rest up. The surface height animates with the stack instead of
// resizing in one step, and the surface stays up briefly after the
// last banner leaves so its exit transition is not clipped.
Window {
    id: win
    objectName: "banners"
    property bool surfaceVisible: false
    visible: surfaceVisible && !ShellState.locked
    color: "transparent"; flags: Qt.FramelessWindowHint
    // F11: narrow outputs shrink the surface instead of
    // clipping the card; RTL mirrors the stack (surfacehost
    // anchors top-left then). 384 = card 360 + margins.
    readonly property bool rtl: Qt.application.layoutDirection
                                === Qt.RightToLeft
    LayoutMirroring.enabled: win.rtl
    LayoutMirroring.childrenInherit: true
    width: Math.min(384, Screen.width - 24)
    readonly property int maxStackHeight:
        Math.max(120, Screen.height - 120)
    // F8: expiry holds while locked, resumes on unlock.
    Connections { target: ShellState
        function onLockedChanged() {
            Notifications.setBannersLocked(ShellState.locked) } }
    Component.onCompleted: {
        Notifications.setBannersLocked(ShellState.locked)
        win.syncBanners(); win.bannersReady = true }
    // Grow instantly (an animated grow clips the incoming banner at
    // the surface edge), shrink animated (an instant shrink clips
    // the outgoing banner's exit). Cards are top-anchored either way,
    // so neither moves the existing stack.
    property real displayHeight: 52
    height: displayHeight
    Behavior on displayHeight { id: heightBehavior
        NumberAnimation { duration: Theme.panelInMs
                          easing.type: Easing.OutQuint } }

    ListModel { id: bannerModel }
    property bool bannersReady: false
    // Cached count: Notifications.banners rebuilds every
    // banner map (with date formatting) in C++ per read, and
    // the rect timer + publish path read .length per tick.
    property int bannerCount: 0

    // Diff Notifications.banners into bannerModel by id: remove gone,
    // insert new at their stack position, refresh changed in place.
    // Existing delegates (and their entry state) survive untouched.
    function syncBanners() {
        var incoming = Notifications.banners
        win.bannerCount = incoming.length
        var i, j
        // Id set first: the removal pass was O(model x incoming)
        // with a ListModel.get() per comparison.
        var incomingIds = {}
        for (j = 0; j < incoming.length; ++j)
            incomingIds[incoming[j].id] = true
        // F9: ids already in the model (reorder/replace)
        // must not replay the alert earcon.
        var previousIds = {}
        for (j = 0; j < bannerModel.count; ++j)
            previousIds[bannerModel.get(j).bannerId] = true
        for (i = bannerModel.count - 1; i >= 0; --i)
            if (!incomingIds[bannerModel.get(i).bannerId])
                bannerModel.remove(i)
        for (i = 0; i < incoming.length; ++i) {
            var json = JSON.stringify(incoming[i])
            var existing = i < bannerModel.count
                ? bannerModel.get(i) : null
            if (existing && existing.bannerId === incoming[i].id) {
                if (existing.bannerJson !== json)
                    bannerModel.setProperty(i, "bannerJson", json)
            } else {
                // Moved within the stack or brand new: insert here;
                // a stale copy further down was removed above only if
                // its id vanished, so drop any duplicate first.
                for (j = bannerModel.count - 1; j > i; --j)
                    if (bannerModel.get(j).bannerId === incoming[i].id)
                        bannerModel.remove(j)
                bannerModel.insert(i, { bannerId: incoming[i].id,
                                        bannerJson: json })
                // New banner: alert earcon (Settings > Sound gates
                // it inside System.playEarcon; the per-app Play
                // sound row gates it here).
                if (win.bannersReady && !previousIds[incoming[i].id]
                        && incoming[i].sound !== false)
                    System.playEarcon("alert")
            }
        }
        if (incoming.length > 0) {
            hideTimer.stop()
            win.surfaceVisible = true
        } else if (win.surfaceVisible) {
            win.trackRects()
            hideTimer.restart()
        }
    }
    Connections { target: Notifications
                  function onBannersChanged() { win.syncBanners();
                                                win.publishRects()
                                                win.trackRects() } }
    // Per-card refraction: toast cards bend at their own edges
    // (effect reads glass-rects-banners.json, Clear study).
    property string _lastRectKey: ""
    function publishRects() {
        if (!toastList) return false
        var out = Theme.glassRects(toastList, 22)
        var key = JSON.stringify(out.map(function(r) {
            return r.map(function(v) {
                return Math.round(v * 2) / 2 }) }))
            + "|" + (win.bannerCount > 0)
        if (key === win._lastRectKey) return false
        win._lastRectKey = key
        ShellPrefs.publishGlassRects("banners", out,
                                     win.bannerCount > 0)
        return true
    }
    property int rectTrackTicks: 0
    property int _rectUnchanged: 0
    function trackRects() { win.rectTrackTicks = Theme.rectTrackTicks
                            win._rectUnchanged = 0
                            rectTimer.restart() }
    // Track slide-in/displaced/exit springs; the last banner's
    // exit keeps its backdrop (claim=false once empty, so it
    // cannot steal identity from a panel opened meanwhile),
    // then the final empty publish releases the marker.
    Timer { id: rectTimer; interval: Theme.rectTrackMs; repeat: true
            onTriggered: {
                if (win.publishRects()) win._rectUnchanged = 0
                else if (++win._rectUnchanged >= 2
                         && win.bannerCount > 0) { stop(); return }
                if (--win.rectTrackTicks <= 0) { stop()
                    if (win.bannerCount === 0) {
                        win._lastRectKey = "[]|false"
                        ShellPrefs.publishGlassRects(
                            "banners", []) } } } }
    onHeightChanged: win.trackRects()
    // Keep the surface mapped for the last banner's exit transition.
    Timer { id: hideTimer; interval: 180
            onTriggered: if (win.bannerCount === 0)
                             win.surfaceVisible = false }

    ListView { id: toastList
        anchors.top: parent.top; anchors.topMargin: 40
        anchors.right: parent.right; anchors.rightMargin: 12
        width: win.width - 24
        // F11: stack capped to the output; overflow stays
        // in the centre instead of running off-screen.
        height: Math.min(contentHeight, win.maxStackHeight)
        spacing: 8
        model: bannerModel
        onContentHeightChanged: {
            var target = Math.max(52, Math.min(contentHeight,
                                  win.maxStackHeight) + 52)
            if (target > win.displayHeight) {
                heightBehavior.enabled = false
                win.displayHeight = target
                heightBehavior.enabled = true
            } else {
                win.displayHeight = target
            }
        }
        interactive: false
        clip: contentHeight > win.maxStackHeight
        keyNavigationEnabled: false
        highlightFollowsCurrentItem: false
        // Slide distance stays inside the surface (384 wide, card
        // right margin 12): 56 clipped the card at the window edge.
        add: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1
                              duration: Theme.reduceMotion ? 0 : 140
                              easing.type: Easing.OutQuint }
            NumberAnimation { property: "x"
                              // Reduce flashing: fade only, no slide.
                              from: Theme.reduceMotion
                                    || Theme.reduceFlashing ? 0 : 28
                              to: 0
                              duration: Theme.reduceMotion
                                        || Theme.reduceFlashing
                                        ? 0 : 200
                              easing.type: Easing.OutQuint }
        }
        remove: Transition {
            NumberAnimation { property: "opacity"; to: 0
                              duration: Theme.reduceMotion ? 0 : 140
                              easing.type: Easing.OutQuint }
            NumberAnimation { property: "x"
                              to: Theme.reduceMotion
                                  || Theme.reduceFlashing ? 0 : 28
                              duration: Theme.reduceMotion
                                        || Theme.reduceFlashing
                                        ? 0 : 140
                              easing.type: Easing.OutQuint }
        }
        displaced: Transition {
            // Transitions have no enabled switch: a zero-duration
            // move is the Reduce Motion form of the spring.
            NumberAnimation { property: "y"
                              duration: Theme.reduceMotion ? 0 : 180
                              easing.type: Easing.OutQuint }
        }
        delegate: Item { id: slot
            required property int bannerId
            required property string bannerJson
            readonly property var item: JSON.parse(slot.bannerJson)
            width: toastList.width; height: card.implicitHeight
            Behavior on height { enabled: !Theme.reduceMotion
                SpringAnimation {
                spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } }
            NotificationCard { id: card; property bool glassPill: true
                backdropSurface: "banners"
                width: slot.width
                item: slot.item
                bannerMode: true
                onCardClicked: {
                    // Default action = open the app. No default:
                    // dismiss the toast and show the centre, where
                    // the item still lives.
                    if (Notifications.invokeDefaultAction(slot.bannerId)) {
                        ShellState.closePanel("notifications")
                    } else {
                        Notifications.dismissBanner(slot.bannerId)
                        ShellState.showPanel("notifications")
                    }
                }
                onActionClicked: key =>
                    Notifications.invokeAction(slot.bannerId, key)
                onHoverHeldChanged: held =>
                    Notifications.setBannerHeld(slot.bannerId, held)
                onSnoozeClicked: Notifications.snooze(slot.bannerId, 15)
                onOptionsClicked: {
                    Notifications.dismissBanner(slot.bannerId)
                    ShellState.showPanel("notifications") }
                onCloseClicked: Notifications.dismissBanner(slot.bannerId) }
        }
    }
}
