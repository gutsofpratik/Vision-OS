import QtQuick
import QtQuick.Window

// Content surface with REAL window corners (batch1137,
// Testing1134 F1-F10). Despite the historical name there is
// NO glass material here (F10): the fill is flat opaque
// content (pure white light / pure dark, Theme.contentSurface
// by default, Terminal profile colour at its call site);
// Clear/Tinted/glassAlpha never move it -- only the sidebar
// and chrome glass change (material law, video f-0232 sidebar
// wallpaper cast / f-0386 dark sidebar / 07:40 maximised
// bottom radius). Do not add blur/refraction/fake sheen.
//
// Only surfaces whose colour DIFFERS from the GlassWindow
// body belong here (Settings pane, Terminal profile): the
// bodyLoader already paints contentSurface cut out under the
// sidebar, so an identical full-window copy was duplicate
// paint that repainted opaque over the sidebar cut-out and
// killed the wallpaper bleed (F1/F6, removed at 17 sites).
// A full-window-width surface here still honours the cut-out
// itself: it insets by sidebarPaneWidth on the divider side
// (mirrored in RTL, F3) and squares the divider corners, so
// a square corner sits at the divider, never poking at the
// outer window corner (F2, Settings).
//
// Geometry is the GlassWindowCornerRect technique: one
// antialiased Rectangle (same AA as the hairline frame, F5;
// no Shape re-tessellation per resize, F6) shifted inside a
// clip so square sides sit off-clip. Radius is NOT capped
// to min(w,h)/2 (F4): on a short/narrow window the rect and
// the frame rect clamp identically, so no wallpaper ring
// opens inside the frame. Per-corner overrides are -1 (auto
// from window state) or >= 0, and must square in side pairs
// (top pair / divider pair -- the only shapes the window
// states and Settings use); anything else warns (F8).
// Decorative only (F7): AT-ignored, no MouseArea, never
// tabbable -- clicks/wheel/keys pass to real content.
Item {
    id: root
    property color color: Theme.contentSurface
    property real radiusTopLeft: -1
    property real radiusTopRight: -1
    property real radiusBottomRight: -1
    property real radiusBottomLeft: -1
    Accessible.ignored: true
    activeFocusOnTab: false
    visible: root.width > 0 && root.height > 0
    readonly property var _win: Window.window
    readonly property bool _rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    // F9: hosts without GlassWindow radii still follow the
    // window state (maximised top square, fullscreen square).
    readonly property real _top: root._win
        && root._win._topRadius !== undefined
        ? root._win._topRadius
        : (root._win && (root._win.visibility === Window.Maximized
                         || root._win.visibility === Window.FullScreen)
           ? 0 : Theme.windowRadius)
    readonly property real _bottom: root._win
        && root._win._bottomRadius !== undefined
        ? root._win._bottomRadius
        : (root._win && root._win.visibility === Window.FullScreen
           ? 0 : Theme.windowRadius)
    // F1/F2: sidebar cut-out, only for a surface spanning the
    // window width (a content-area surface is already clear
    // of the sidebar and must not inset again).
    readonly property real _cut: root._win
        && root._win.sidebarPaneWidth !== undefined
        && root.width >= root._win.width - 1
        ? Math.max(0, Math.min(root.width, root._win.sidebarPaneWidth))
        : 0
    readonly property bool _dividerLeft: root._cut > 0 && !root._rtl
    readonly property bool _dividerRight: root._cut > 0 && root._rtl
    // F3: overrides are authored LTR (Settings squares its
    // divider side); mirror them in RTL like the body cut-out.
    readonly property real _oTL: root._rtl ? root.radiusTopRight
                                           : root.radiusTopLeft
    readonly property real _oTR: root._rtl ? root.radiusTopLeft
                                           : root.radiusTopRight
    readonly property real _oBR: root._rtl ? root.radiusBottomLeft
                                           : root.radiusBottomRight
    readonly property real _oBL: root._rtl ? root.radiusBottomRight
                                           : root.radiusBottomLeft
    function _r(override, auto) {
        return (override === -1 || !(override >= 0))
               ? auto : override
    }
    readonly property real _rTL: root._dividerLeft ? 0
                                 : root._r(root._oTL, root._top)
    readonly property real _rTR: root._dividerRight ? 0
                                 : root._r(root._oTR, root._top)
    readonly property real _rBR: root._dividerRight ? 0
                                 : root._r(root._oBR, root._bottom)
    readonly property real _rBL: root._dividerLeft ? 0
                                 : root._r(root._oBL, root._bottom)
    readonly property real _rMax: Math.max(root._rTL, root._rTR,
                                           root._rBR, root._rBL)
    readonly property bool _leftSquare: root._rTL === 0
                                        && root._rBL === 0
                                        && root._rMax > 0
    readonly property bool _rightSquare: root._rTR === 0
                                         && root._rBR === 0
                                         && root._rMax > 0
    readonly property bool _topSquare: root._rTL === 0
                                       && root._rTR === 0
                                       && root._rMax > 0
    readonly property bool _bottomSquare: root._rBL === 0
                                          && root._rBR === 0
                                          && root._rMax > 0
    function _validate() {
        const vals = [root.radiusTopLeft, root.radiusTopRight,
                      root.radiusBottomRight, root.radiusBottomLeft]
        for (let i = 0; i < vals.length; ++i) {
            const v = vals[i]
            if (isNaN(v) || (v < 0 && v !== -1))
                console.warn("GlassSurface batch1137: bad radius "
                             + "override", v, "(-1 = auto, else >= 0)")
        }
        const zeros = [root._rTL, root._rTR, root._rBR, root._rBL]
                      .filter(r => r === 0).length
        if (zeros === 1 || zeros === 3)
            console.warn("GlassSurface batch1137: square corners "
                         + "must come in side pairs")
    }
    Component.onCompleted: root._validate()
    onRadiusTopLeftChanged: root._validate()
    onRadiusTopRightChanged: root._validate()
    onRadiusBottomRightChanged: root._validate()
    onRadiusBottomLeftChanged: root._validate()
    Item {
        clip: true
        Accessible.ignored: true
        x: root._rtl ? 0 : root._cut
        width: Math.max(0, root.width - root._cut)
        height: root.height
        Rectangle {
            antialiasing: true
            Accessible.ignored: true
            color: root.color
            radius: root._rMax
            x: root._leftSquare ? -root._rMax : 0
            y: root._topSquare ? -root._rMax : 0
            width: parent.width
                   + (root._leftSquare || root._rightSquare
                      ? root._rMax : 0)
            height: parent.height
                    + (root._topSquare || root._bottomSquare
                       ? root._rMax : 0)
        }
    }
}
