#!/usr/bin/env python3
"""Guard: Files context menus stay removal-based (Dec 23, 2026).

The pure item sets are unit-tested in contextmenu-test.cpp;
this guard pins the QML/backend wiring those sets depend on:
menus built fresh from contextMenuIds/backgroundMenuIds, no
enabled:/why: (faded) rows in either menu builder, Open With
submenu from real installed apps, Set as Wallpaper submenu
(Desktop / Lock Screen) wired to the shared wallpaper store
keys the shell renders.
"""
import pathlib
import sys

app = pathlib.Path(__file__).resolve().parent.parent
main_qml = (app / "qml" / "Main.qml").read_text()
model_cpp = (app / "src" / "filesmodel.cpp").read_text()
model_h = (app / "src" / "filesmodel.h").read_text()
cmake = (app / "CMakeLists.txt").read_text()

checks = 0
failures = []


def check(what, cond):
    global checks
    checks += 1
    if not cond:
        failures.append(what)


def section(text, start, end):
    i = text.index(start)
    j = text.index(end, i)
    return text[i:j]


builders = section(main_qml, "function buildFileMenuModel()",
                   "GlassContextMenu { id: fileMenu")
check("file menu built from contextMenuIds",
      "contextMenuIds(paths)" in builders)
check("background menu built from backgroundMenuIds",
      "backgroundMenuIds(win.tabs.length)" in builders)
# Removal, never faded: no disabled-row grammar in either
# context-menu builder.
check("no enabled: rows in context menus",
      "enabled:" not in builders)
check("no why: rows in context menus", "why:" not in builders)
# Image menu surface.
check("Open With label", 'qsTr("Open With")' in builders)
check("Open With submenu from real installed apps",
      "openWithApps(paths[0])" in builders)
check("Open With app leaf ids",
      '"openwithapp:" + apps[a].id' in builders)
check("Open With Other chooser kept",
      'qsTr("Other…")' in builders)
check("Set as Wallpaper label",
      'qsTr("Set as Wallpaper")' in builders)
check("wallpaper Desktop leaf",
      'id: "wallpaper:desktop"' in builders)
check("wallpaper Lock Screen leaf",
      'id: "wallpaper:lock"' in builders)
check("archive verbs still labelled for archives",
      'qsTr("Browse Archive…")' in builders
      and 'qsTr("Extract Here")' in builders)
# Menus rebuild at open time (selection/apps are live data).
check("file menu rebuilt on open",
      "fileMenu.model = win.buildFileMenuModel()" in main_qml)
check("background menu rebuilt on open",
      "bgMenu.model = win.buildBgMenuModel()" in main_qml)
check("both panes route through openFileMenu",
      main_qml.count("win.openFileMenu(x, y)") == 2)
check("both panes route through openBgMenu",
      main_qml.count("win.openBgMenu(x, y)") == 2)
check("no static fileMenu model left",
      "fileMenu.openAt" not in main_qml.replace(
          "fileMenu.openAt(x, y)\n    }", ""))
# Leaf dispatch.
check("openwithapp dispatch",
      "openWithPaths(selectedPaths()" in main_qml)
check("wallpaper dispatch",
      "setAsWallpaper(selectedPaths()[0]" in main_qml)
# Backend: Set as Wallpaper delegates to the ONE shared apply
# contract (common/glasswallpaper.h applyCustomWallpaper, same
# path Settings' picker takes): validated copy into
# GlassOS/wallpapers, wallpaper/* keys in one sync, lockSame
# cleared for lock, greeter mirror refreshed. The keys live in
# the common header now, not re-implemented per app.
check("wallpaper delegates to shared apply contract",
      "GlassWallpaper::applyCustomWallpaper(target, src)"
      in model_cpp)
common_h = (app / ".." / ".." / "common"
            / "glasswallpaper.h").read_text()
for key in ("wallpaper/lockSame", "lock-greeter",
            "/GlassOS/wallpapers"):
    check(f"shared contract carries {key}", key in common_h)
check("wallpaper formats gated to Settings picker set",
      "isWallpaperSuffix" in model_cpp)
check("contextMenuIds declared", "contextMenuIds" in model_h)
check("setAsWallpaper declared", "setAsWallpaper" in model_h)
check("contextmenu.cpp in build",
      "src/contextmenu.cpp" in cmake)
# Dec 26 slim right-click: three-dot owns the removed items.
check("more menu built from moreMenuIds",
      "moreMenuIds()" in builders)
check("more menu rebuilt on open",
      "moreMenu.model = win.buildMoreMenuModel()" in main_qml)
check("Open in New Tab gone from menus",
      'qsTr("Open in New Tab")' not in main_qml)
check("+ New submenu labelled",
      'qsTr("+ New")' in builders
      and 'id: "new:text"' in builders
      and 'id: "new:folder"' in builders)
check("new-file dispatch", "createFile(id.substring(4))"
      in main_qml)
check("createFile declared", "createFile" in model_h)
check("folder terminal dispatch",
      "openTerminalAt(selectedPaths()[0])" in main_qml)
check("protected menu gate wired",
      "isProtectedMenuPath" in model_cpp
      and "anyProtected" in model_cpp)

if failures:
    print("FAILURES:")
    for f in failures:
        print(" -", f)
    sys.exit(1)
print(f"ALL PASS ({checks}/{checks} guard checks)")
