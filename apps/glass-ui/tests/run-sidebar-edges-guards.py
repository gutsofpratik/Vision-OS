#!/usr/bin/env python3
"""Guards: sidebar strip / rough corners / search overlap
(Pratik Dec 26, 2026 photos).

Roots pinned here:
- GlassSidebar painted a full-height square-off rect over its
  own translucent fill: alpha composited to ~0.97, a 22px
  near-black strip at the content edge. Single Shape path now.
- 16 apps painted square full-window rects over the rounded
  body: rough square corners. GlassSurface everywhere.
- Files/Store sidebarPaneWidth snapped/mismatched the pane
  (Store 224 vs 216 = 8px wallpaper strip).
- Search breakpoints keyed on window width while the sidebar
  eats 216px: search overlapped nav/title/segmented.
- Settings search scrolled under the traffic lights; preload
  stagger 45s/20s incubated groups on click.
- Terminal options gear lived only in the hover capsule.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
fails = []
checks = 0


def read(rel):
    return (ROOT / rel).read_text()


def has(rel, needle, label):
    global checks
    checks += 1
    if needle not in read(rel):
        fails.append(f"{label}: {rel} lacks {needle!r}")


def lacks(rel, needle, label):
    global checks
    checks += 1
    if needle in read(rel):
        fails.append(f"{label}: {rel} still has {needle!r}")


SB = "apps/glass-ui/qml/GlassSidebar.qml"
has(SB, "ShapePath", "sidebar single path")
has(SB, "antialiasing: true", "sidebar AA")
lacks(SB, "width: Theme.windowRadius; color: root.color",
      "no square-off strip")
lacks(SB, "Math.min(1, root.color.a", "no opaque scroll-edge band")

has("apps/glass-ui/qml/Theme.qml",
    "Qt.rgba(0.13, 0.13, 0.14, 0.70 + glassAlpha * 0.16)",
    "dark sidebar more transparent")
has("apps/glass-ui/qml/GlassWindow.qml",
    "property real sidebarPaneWidth", "pane width real")
has("apps/glass-ui/qml/GlassWindowCornerRect.qml",
    "antialiasing: true", "corner rect AA")
has("apps/glass-ui/CMakeLists.txt", "qml/GlassSurface.qml",
    "GlassSurface registered")

for app in ("books browser code contacts dictionary fonts help "
            "mail maps messages passwords podcasts presentation "
            "recorder spreadsheet stickies writer").split():
    rel = f"apps/glass-{app}/qml/Main.qml"
    has(rel, "GlassSurface { anchors.fill: parent; z: -1",
        f"{app} rounded surface")
    lacks(rel, '"#17171c" : "#ececf0"', f"{app} pure content")

has("apps/glass-files/qml/Main.qml",
    "sidebarPaneWidth: sidebar.width", "Files pane tracks")
has("apps/glass-store/qml/Main.qml",
    "sidebarPaneWidth: sidebar.width", "Store pane tracks")
lacks("apps/glass-store/qml/Main.qml", "sidebarOpen ? 224",
      "Store no 8px strip")
has("apps/glass-files/qml/Main.qml", "toolbar.width < 620",
    "Files search toolbar-relative")
has("apps/glass-calendar/qml/Main.qml",
    "visible: !win.searchOpen || toolbar.width >= 760",
    "Calendar segmented yields to search")
has("apps/glass-photos/qml/Main.qml", "toolbar.width >= 760",
    "Photos segmented yields")
has("apps/glass-settings/qml/Main.qml",
    "Pinned search header", "Settings search pinned")
has("apps/glass-settings/qml/Main.qml", "anchors.topMargin: 90",
    "Settings sidebar scroll below search")
lacks("apps/glass-settings/qml/Main.qml", "? 45000 : 20000",
      "Settings preload not 45s")
has("apps/glass-terminal/qml/Main.qml", 'name: "gear"',
    "Terminal options gear")
has("apps/glass-terminal/qml/Main.qml", "id: optionsBtn",
    "Terminal persistent options")

# No app may paint a square full-window themed rect again.
for main in sorted(ROOT.glob("apps/*/qml/Main.qml")):
    t = main.read_text()
    checks += 1
    if re.search(r'Rectangle \{ anchors\.fill: parent; z: -1; '
                 r'color: Theme\.dark', t):
        fails.append(f"square full-window rect: {main}")

print(f"sidebar-edges guards: {checks} checks, "
      f"{len(fails)} failures")
for f in fails:
    print("FAIL", f)
sys.exit(1 if fails else 0)
