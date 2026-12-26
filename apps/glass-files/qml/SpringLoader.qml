import QtQuick
// batch727: Testing batch724 F1-F10.
// Spring-loaded folders (Finder grammar): resting a drag over an
// accepted folder for delayMs opens that folder in the pane the
// drag is over, so the drag can keep drilling down and drop
// inside. One loader per window (Main owns it); every folder
// DropArea arms/disarms it, so moving folder-to-folder replaces
// the pending target instead of stacking timers.
//
// Cancel routes: drag-leave (disarm, only the pending target),
// Escape (cancel, wired in Main), and any completed drop
// (commit). Space while armed opens immediately (fireNow),
// as in Finder. Opening is real navigation: the pane model
// navigates (history pushed, Back returns), except Columns,
// whose opener selects the folder and opens the next Miller
// column without moving the root. Trash never springs (Finder
// does not open it mid-drag), and neither does the folder the
// pane already shows.
Item {
    id: root
    visible: false; width: 0; height: 0
    // Finder spring-loading delay, medium notch.
    property int delayMs: 700
    // Clamped so a stray <=0/huge delay cannot desync bar/timer.
    readonly property int effectiveDelayMs:
        Math.max(50, Math.min(3000, delayMs))
    property string pendingPath: ""
    property var pendingModel: null
    property var pendingOpener: null
    // Arming surface identity: only that instance shows the bar,
    // even when sidebar/breadcrumb/list share path+model.
    property var pendingSurface: null
    property double armedAtMs: 0
    // Brief completion flash state (fire/fireNow only).
    property var completedSurface: null
    property string completedPath: ""
    readonly property bool armed: springTimer.running
    function elapsedFraction() {
        if (!armed || armedAtMs <= 0) return 0
        return Math.max(0, Math.min(1,
            (Date.now() - armedAtMs) / effectiveDelayMs)) }
    function remainingMs() {
        return Math.max(0, effectiveDelayMs
            * (1 - elapsedFraction())) }
    function isPendingSurface(surface) {
        return armed && surface !== null && surface !== undefined
               && pendingSurface === surface }
    function isCompletedSurface(surface) {
        return surface !== null && surface !== undefined
               && completedSurface === surface }
    signal opened(string path)
    signal cancelled(string path)

    function isPending(path, model) {
        return root.armed && root.pendingPath === path
               && root.pendingModel === model
    }
    // Arm (or replace) the pending open. Returns false when the
    // target must not spring: no path/model, the pane's current
    // folder (nothing to open; a Columns opener still arms, it
    // opens a column, not the root), or Trash.
    function arm(path, model, opener, surface) {
        if (!path || path.length === 0 || !model) return false
        if (!opener && model.path === path) return false
        if (model.standardPath
                && path === model.standardPath("trash"))
            return false
        // Re-entering the same target without leaving (overlap
        // echoes) must not restart the delay.
        if (root.isPending(path, model)) {
            // Same target, new surface: move the bar, keep timer.
            if (surface) root.pendingSurface = surface
            return true }
        root.pendingPath = path
        root.pendingModel = model
        root.pendingOpener = opener || null
        root.pendingSurface = surface || null
        root.completedSurface = null; root.completedPath = ""
        completedTimer.stop()
        root.armedAtMs = Date.now()
        springTimer.restart()
        return true
    }
    // Drag left a folder: cancel only if it is the pending one,
    // so leaving folder A after entering folder B keeps B armed.
    function disarm(path, model) {
        if (root.pendingPath === path
                && root.pendingModel === model)
            root.cancel()
    }
    // Escape: abandon the pending open, drag itself untouched
    // (the compositor may also cancel the native drag; either
    // way nothing springs).
    function cancel() {
        root.completedSurface = null; root.completedPath = ""
        completedTimer.stop()
        if (!root.armed) { root.clear(); return }
        const path = root.pendingPath
        root.clear()
        root.cancelled(path)
    }
    // A drop landed: the pending open is moot, silently.
    function commit() {
        root.completedSurface = null; root.completedPath = ""
        completedTimer.stop(); root.clear() }
    function clear() {
        springTimer.stop()
        root.pendingPath = ""
        root.pendingModel = null
        root.pendingOpener = null
        root.pendingSurface = null
        root.armedAtMs = 0
    }
    // Space while hovering: open now instead of waiting.
    function fireNow() { if (root.armed) root.fire() }
    function fire() {
        const path = root.pendingPath
        const model = root.pendingModel
        const opener = root.pendingOpener
        const surface = root.pendingSurface
        // Clear first: navigating destroys the hovered delegate,
        // whose destruction disarms — that must be a no-op here,
        // not a cancel of the next target.
        root.clear()
        root.completedSurface = surface
        root.completedPath = path
        completedTimer.restart()
        if (opener) opener()
        else if (model) model.navigate(path)
        root.opened(path)
    }
    Timer { id: springTimer; interval: root.effectiveDelayMs; repeat: false
            onTriggered: root.fire() }
    Timer { id: completedTimer; interval: 200; repeat: false
            onTriggered: { root.completedSurface = null
                           root.completedPath = "" } }
}
