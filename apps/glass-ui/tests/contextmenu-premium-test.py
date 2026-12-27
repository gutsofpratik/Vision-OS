#!/usr/bin/env python3
"""Premium context-menu guard (Pratik Dec 23, 2026: right-click
menu read stock/default, not Mac premium).

Static grammar checks over the three menu surfaces this lane
owns -- shared app GlassContextMenu, shell desktop menu
(Wallpaper.qml), foreign GTK/Qt compat menus -- plus the
packaging that ships the compat theme to installed systems.
Dock/MenuBar menus are other lanes' files and are not asserted
here beyond the shared tokens they already read.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
fails = []
count = 0


def check(cond, msg):
    global count
    count += 1
    if not cond:
        fails.append(msg)


def read(rel):
    return (ROOT / rel).read_text()


menu = read("apps/glass-ui/qml/GlassContextMenu.qml")
theme = read("apps/glass-ui/qml/Theme.qml")
shell_theme = read("shell/qml/Theme.qml")
wall = read("shell/qml/Wallpaper.qml")
pkg = read("packaging/glass-shell/PKGBUILD")
kde = read("profile/airootfs/etc/xdg/kdeglobals")

# --- shared app menu material: GlassPanel, not flat rect ---
check(menu.count("GlassPanel {") >= 2, "menu+submenu use GlassPanel material")
check("id: panel" in menu and "color: root.panelColor" in menu,
      "panel keeps menuGlass fill")
check("radius: Theme.radiusMenu" in menu, "panel radius token")
check("border.color: Theme.panelHairline" in menu, "panel hairline")
# no shadow at all (Pratik Dec 24), no hard offset pair
check("Theme.shadowOpacities" not in menu
      and "Theme.shadowSoft" not in menu,
      "no shadow stack on menu+submenu")
check("y: panel.y + 5" not in menu and "y: subPanel.y + 5" not in menu,
      "hard offset shadow pair gone")
# single hover pill per panel, fade-in, snap tracking
check("id: menuPill" in menu and "id: subPill" in menu,
      "one hover pill per panel")
check(menu.count("radius: Theme.radiusMenuItem") >= 2,
      "pill concentric radius token")
check("root._rowOffset(root.model," in menu, "pill tracks row offset")
check("root._rowOffset(root._subModel," in menu,
      "submenu pill tracks row offset")
check("anchors.leftMargin: 5; anchors.rightMargin: 5" not in menu,
      "per-row highlight rects gone")
check("Behavior on opacity" in menu, "pill/panel fade behaviour")
# separators label-aligned
check("anchors.leftMargin: root._rtl ? 10 : root._labelX" in menu,
      "separator aligns to label column")
check("anchors.leftMargin: root._rtl ? 10 : root._subLabelX" in menu,
      "submenu separator aligns to label column")
# icon/check/chevron/shortcut grammar
check(": root._labelX - 25" in menu and "width: 16; height: 16" in menu,
      "16px leading icon column")
check('"chevron-right"' in menu and '"chevron-left"' in menu,
      "submenu chevron drawn")
check("font.pixelSize: Theme.subhead" in menu,
      "shortcut tail quiet subhead")
check("font.letterSpacing: 0.3" in menu, "shortcut tracking")
check("Theme.menuDisabledOpacity" in menu,
      "disabled rows fade (top-bar rule preserved)")
check("Theme.danger" in menu, "danger rows red")
# entrance subtle, corner origin
check("0.98" in menu and "0.97" not in menu, "entrance scale 0.98")
check("_panelOrigin" in menu, "corner-origin entrance")
# keyboard/submenu behaviour untouched
for key in ("Qt.Key_Escape", "Qt.Key_Up", "Qt.Key_Down",
            "Qt.Key_Right", "Qt.Key_Left", "hoverParent",
            "openSubmenu", "activateSub"):
    check(key in menu, f"menu behaviour kept: {key}")

# --- theme tokens, both themes in sync ---
for name, src in (("glass-ui", theme), ("shell", shell_theme)):
    check("radiusMenuItem: 7" in src, f"{name} radiusMenuItem token")
    check("radiusMenu: 14" in src, f"{name} radiusMenu token")
check("Qt.rgba(0.16, 0.16, 0.17, 0.82)" in theme,
      "dark menuGlass eased alpha")
check("Qt.rgba(0.98, 0.98, 0.99, 0.84)" in theme,
      "light menuGlass eased alpha")
check("menuRow: 28" in theme, "28px menu row grammar")

# --- shell desktop menu ---
check("height: deskMenuRow.modelData.sep ? 9 : 28" in wall,
      "desktop row 28px (was 27)")
check("radius: Theme.radiusMenuItem" in wall,
      "desktop pill concentric radius")
check("property bool showGlyph: true" in wall,
      "submenu glyph column optional")
check("DeskMenuRow { showGlyph: false; inSubmenu: true }" in wall,
      "Sort submenu checkmark-only, no glyph crowding")
check("deskMenuRow.showGlyph ? 42 : 28" in wall,
      "desktop label column aligned both modes")
check("width: 240; height: deskCtxCol.implicitHeight + 12" in wall,
      "desktop menu width 240")
check('name: "chevron-right"; width: 13; height: 13' in wall,
      "desktop chevron 13px")
check("backdropSurface: \"wallpaper\"" in wall,
      "desktop menu refraction backdrop kept")
check("win.deskSubMenu === \"sort\" ? 158 : 214" in wall,
      "submenu top aligns to its 28px row")

# --- foreign compat menus: GTK theme + KDE selection ---
for d in ("gtk-3.0", "gtk-4.0"):
    ini = read(f"profile/airootfs/etc/xdg/{d}/settings.ini")
    check("gtk-theme-name=VisionGlass" in ini,
          f"{d} selects VisionGlass (not stock Adwaita)")
    check("gtk-font-name=Inter 10" in ini, f"{d} Inter font kept")
    for v in ("gtk.css", "gtk-dark.css"):
        css = read(f"profile/airootfs/usr/share/themes/VisionGlass/{d}/{v}")
        check("@import url(" in css, f"{d}/{v} keeps base theme")
        check("border-radius: 14px" in css, f"{d}/{v} menu radius 14")
        check("border-radius: 7px" in css, f"{d}/{v} pill radius 7")
        check("min-height: 28px" in css, f"{d}/{v} 28px rows")
        check("#0a84ff" in css, f"{d}/{v} accent hover pill")
        check("font-family: Inter" in css, f"{d}/{v} Inter")
        check("letter-spacing: 0.3px" in css,
              f"{d}/{v} quiet accelerator")
check("[Colors:Selection]" in kde, "KDE selection colours present")
check("BackgroundNormal=10,132,255" in kde,
      "KDE menu highlight is Vision accent")
check("menuFont=Inter," in kde, "KDE menu font Inter kept")

# --- packaging ships it to installed systems, with guards ---
check("usr/share/themes/VisionGlass/$d/$v" in pkg,
      "PKGBUILD installs VisionGlass theme")
check("gtk-theme-name=VisionGlass" in pkg,
      "PKGBUILD guards theme selection")
check("border-radius: 14px" in pkg,
      "PKGBUILD guards menu radius in shipped CSS")
check("BackgroundNormal=10,132,255" in pkg,
      "PKGBUILD guards KDE selection accent")

print(f"contextmenu-premium: {count - len(fails)}/{count} passed")
for f in fails:
    print("FAIL:", f)
sys.exit(1 if fails else 0)
