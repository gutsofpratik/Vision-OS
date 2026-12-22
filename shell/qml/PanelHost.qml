// PanelHost: the ONE host for every shell panel (Pratik
// Dec 22 2026 19:28 IST: "pura hata ke phirse banao").
//
// Old system deleted: six hand-rolled Loaders in Main.qml
// with item!==null latches (panels + backdrop canvases held
// in RAM forever after first open, idle RSS 108->496 MB),
// an idle prewarm timer, per-panel configured-flag gates,
// per-panel focus-retry/dismiss-timer layers and
// input-mask hacks in surfacehost.cpp. Panels toggled state
// but never presented in the VM (fixround2 gen648.1).
//
// New rules, all in this one component:
// - Created ON DEMAND: the panel Window exists only while
//   open. Loader.active follows ShellState directly, so
//   closing destroys the surface and every delegate/canvas
//   it held; idle holds zero panel memory. No prewarm.
// - Synchronous creation on the click (asynchronous:false):
//   no async incubation race where open flips before the
//   surface exists. Configure layer-shell BEFORE the window
//   can map: the panel's visible binding is `entered`, which
//   only this host flips, after SurfaceHost.configure().
// - One dismiss path: losing activation while open is an
//   outside click. ShellState.closePanel records it so the
//   menu-bar click that caused it cannot toggle-reopen.
//   Esc is each panel's Shortcut; toggle is ShellState.
// - Open latency is measured click->configured and
//   click->first-frame and logged (panel-open lines), so
//   "slow panel" is a number, not a feeling.
import QtQuick
import GlassShell

Item {
    id: host
    // ShellState panel id: search/launcher/controlcentre/
    // notifications/widgets/accessibility.
    property string panelId: ""
    property string source: ""
    readonly property bool open: ShellState.isOpen(panelId)
    property double _openRequestedMs: 0
    property bool _wasActive: false

    onOpenChanged: if (open) _openRequestedMs = Date.now()

    Loader {
        id: loader
        active: host.open
        asynchronous: false
        source: host.source
        onLoaded: {
            SurfaceHost.configure(item)
            var now = Date.now()
            System.logShellEvent("panel-open " + host.panelId
                + " created+configured "
                + (now - host._openRequestedMs) + "ms")
            host._wasActive = false
            // Map only now: layer anchors/keyboard are set.
            item.entered = true
            item.requestActivate()
        }
    }

    Connections {
        target: loader.item
        ignoreUnknownSignals: true
        function onActiveChanged() {
            if (!loader.item) return
            if (loader.item.active) {
                host._wasActive = true
            } else if (host.open && host._wasActive) {
                // Outside click. A panel that never gained
                // activation closes via its menu-bar toggle,
                // Esc, or its in-surface click-away instead --
                // deactivation of a never-active surface is
                // not a user click.
                ShellState.closePanel(host.panelId, "outside")
            }
        }
        function onFrameSwapped() {
            if (host._openRequestedMs > 0) {
                System.logShellEvent("panel-open "
                    + host.panelId + " first-frame "
                    + (Date.now() - host._openRequestedMs)
                    + "ms")
                host._openRequestedMs = 0
            }
        }
    }
}
