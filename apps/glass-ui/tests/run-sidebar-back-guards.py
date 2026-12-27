#!/usr/bin/env python3
"""Guards: sidebar toggle + back button redesign (Dec 23, 2026).

Pratik: hide/show sidebar icon ugly everywhere, Photos header
misaligned with sidebar hidden, all back buttons ugly. Roots:
sidebar.svg was GNOME rect+chevron, chevron-*.svg were solid
triangles. These guards pin the glyph shapes, the two shared
components, per-app adoption, and the removed duplicate backs.
"""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[3]
fails, checks = [], 0
def read(p): return (ROOT / p).read_text()
def has(p, needle, why):
    global checks; checks += 1
    if needle not in read(p): fails.append(f"{p}: missing {needle!r} ({why})")
def lacks(p, needle, why):
    global checks; checks += 1
    if needle in read(p): fails.append(f"{p}: still has {needle!r} ({why})")

ICON = "assets/system-icons/mactahoe/"
# Glyph shapes: stroke chevrons, sidebar.left, no triangles.
for name in ["chevron-left", "chevron-right", "chevron-down", "chevron-up"]:
    has(ICON + name + ".svg", 'stroke="#ffffff"', "stroke chevron, tintable")
    has(ICON + name + ".svg", 'stroke-linecap="round"', "round caps")
    lacks(ICON + name + ".svg", "Z\"", "no filled triangle")
has(ICON + "sidebar.svg", "<rect", "sidebar rounded rect")
has(ICON + "sidebar.svg", 'fill-opacity="0.38"', "tinted left pane")
lacks(ICON + "sidebar.svg", "4.2422", "no GNOME chevron inside")

# Shared components + registration + tokens.
for comp in ["GlassSidebarToggle", "GlassNavButtons"]:
    has("apps/glass-ui/CMakeLists.txt", f"qml/{comp}.qml", "registered")
has("apps/glass-ui/qml/GlassSidebarToggle.qml", 'qsTr("Hide Sidebar")', "action label")
has("apps/glass-ui/qml/GlassSidebarToggle.qml", 'qsTr("Show Sidebar")', "action label")
has("apps/glass-ui/qml/GlassSidebarToggle.qml", "selected: false", "quiet, no slab")
has("apps/glass-ui/qml/GlassNavButtons.qml", "showForward", "single-back mode")
has("apps/glass-ui/qml/Theme.qml", "disabledGlyph", "pale disabled chevron")
has("apps/glass-ui/qml/GlassIconButton.qml", "Theme.disabledGlyph", "uses pale glyph")
has("apps/glass-ui/qml/GlassIconButton.qml", "glyphSize", "small-hit glyph override")
has("apps/glass-ui/qml/GlassIconButton.qml", "_pressedVisual ? Theme.sidebarSelectionHover",
    "pressed pill")

# Sidebar toggle adoption: one shared component, fixed x=78 cluster.
for app in ["glass-files", "glass-photos", "glass-notes", "glass-text",
            "glass-disks", "glass-store", "glass-music", "glass-reminders"]:
    p = f"apps/{app}/qml/Main.qml"
    has(p, "GlassSidebarToggle", "shared toggle")
    has(p, "x: 78; y: 5", "fixed cluster position")
for app in ["glass-weather", "glass-calculator", "glass-calendar"]:
    has(f"apps/{app}/qml/Main.qml", "GlassSidebarToggle", "shared toggle")
lacks("apps/glass-photos/qml/Main.qml", "x: win.sidebarOpen ? sidebar.x", "no jumping toggle")
lacks("apps/glass-text/qml/Main.qml", 'label: qsTr("Documents")', "action label")
lacks("apps/glass-disks/qml/Main.qml", 'label: qsTr("View"); toggle: true', "no View slab")
lacks("apps/glass-calculator/qml/Main.qml", 'label: qsTr("History")', "action label")
has("apps/glass-photos/qml/Main.qml", "win.sidebarOpen ? 8 : 128",
    "toolbar clears cluster when hidden")
has("apps/glass-files/qml/Main.qml", "win.sidebarOpen ? 4 : 120",
    "toolbar clears cluster when hidden")

# Back adoption + duplicate removal.
for app in ["glass-files", "glass-settings", "glass-photos",
            "glass-store", "glass-mail", "glass-presentation"]:
    has(f"apps/{app}/qml/Main.qml", "GlassNavButtons", "shared back capsule")
lacks("apps/glass-store/qml/Main.qml", "\\u2039 Back", "no text-font chevron")
lacks("apps/glass-presentation/qml/Main.qml", "← Prev", "no text arrow")
lacks("shell/qml/MenuBar.qml", "injected custom controls", "no menu-bar back pill")
lacks("apps/glass-ui/qml/GlassWindow.qml", '{ icon: "chevron-left", label: qsTr("Back")',
      "no injected duplicate back")
has("apps/glass-ui/qml/GlassWindow.qml", "GlassTooltip", "undo/redo tooltip")
has("apps/glass-settings/qml/Main.qml", "glassControls: false", "settings opt-out kept")
lacks("shell/qml/ControlCentre.qml", 'icon: "sidebar"', "Stage has own glyph")
has("apps/glass-calendar/qml/Main.qml", "glyphSize: 13", "mini-month glyph fits hit")

print(f"sidebar-back guards: {checks} checks, {len(fails)} failures")
for f in fails: print("GUARD:", f)
sys.exit(1 if fails else 0)
