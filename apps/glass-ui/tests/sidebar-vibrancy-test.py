#!/usr/bin/env python3
"""Sidebar vibrancy regression (Pratik Dec 27: ALL sidebars not mac).
Static harness: shared-layer invariants + all-21-app coverage."""
import pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (ROOT / p).read_text(errors="ignore")
fails = []
def ck(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok: fails.append(name)

W = read("apps/glass-ui/qml/GlassWindow.qml")
S = read("apps/glass-ui/qml/GlassSidebar.qml")
T = read("apps/glass-ui/qml/Theme.qml")
I = read("apps/glass-ui/qml/SidebarItem.qml")
B = read("apps/glass-ui/src/glassblur.cpp")
C = read("apps/glass-ui/CMakeLists.txt")

ck("blur-behind requested for sidebar region (KWindowEffects)",
   "enableBlurBehind" in B and "GlassBlur.apply" in W
   and "_syncSidebarBlur" in W)
ck("blur syncs on pane width/resize/solid-glass, off when solid",
   all(x in W for x in ("onSidebarPaneWidthChanged",
       "onSidebarRightPaneWidthChanged", "onWidthChanged",
       "onSolidGlassChanged", "!Theme.solidGlass")))
ck("KF6 WindowSystem optional at build, packaged dep present",
   "KF6WindowSystem QUIET" in C and "GLASS_HAVE_KWINDOWSYSTEM" in C
   and "kwindowsystem" in read("packaging/glass-ui/PKGBUILD"))
ck("flat frost: no sheen/shade gradient overlay in GlassSidebar",
   "glassSheenTop" not in S and "glassShadeBottom" not in S
   and 'glassShadeBottom: "transparent"' in T)
ck("dark sidebar tint dropped now blur averages wallpaper",
   "0.64 + glassAlpha * 0.24" in T)
ck("selection default greyBlue (mac), blueSlab opt-in only",
   'selectedStyle: "greyBlue"' in I)
ck("unselected glyph = label ink, not muted",
   ": Theme.text } // Dec 27" in I)
ck("single-path fill + hairline divider retained",
   "ShapePath" in S and "Theme.separator" in S)
ck("sidebar alpha follows actual blur availability (VM no-blur frost)",
   "sidebarBlurAvailable" in T and "GlassBlur.available" in W and "0.92 + glassAlpha * 0.08" in T
   and "Q_PROPERTY(bool available" in read("apps/glass-ui/src/glassblur.h")
   and "bool GlassBlur::available" in B and "vmRenderer()" in B)
ck("self-register never no-op-assigns 0 (binding preservation)",
   'physW !== 0 || root._registered === "left"' in S
   and 'physW !== 0 || root._registered === "right"' in S)
ck("calculator orange key label is = in every mode",
   'k("=", "enter", "eq")' in read("apps/glass-calculator/qml/Main.qml")
   and 'k("=", "eq", "eq")' in read("apps/glass-calculator/qml/Main.qml"))
ck("no duplicate onVisibleChanged in GlassWindow",
   W.count("onVisibleChanged:") == 1)

APPS = ("about archive calculator calendar camera clock disks files "
        "monitor music notes photos reminders screenshot settings "
        "store terminal text translate weather mirror").split()
NO_SIDEBAR = {"archive", "camera", "clock", "monitor",
              "screenshot", "terminal"}  # mac equivalents: none
for a in APPS:
    txt = "\n".join(p.read_text(errors="ignore") for p in
                    (ROOT / f"apps/glass-{a}").rglob("*.qml"))
    if a in NO_SIDEBAR:
        ck(f"{a}: no sidebar (mac-correct), no slab override",
           "GlassSidebar {" not in txt)
    else:
        ck(f"{a}: shared GlassSidebar + cut-out (bound or self-registered)",
           "GlassSidebar {" in txt and ("sidebarPaneWidth" in txt
               or "_registerPane" in S))
    overrides = [m.group(1) for m in re.finditer(
        r"GlassSidebar \{(.{0,300}?)(?:\n\s*\w|\Z)", txt, re.S)
        for m2 in [re.search(r"color:\s*([^\n/]+)", m.group(1))]
        if m2 and "Theme.sidebarGlass" not in m2.group(1)]
    ck(f"{a}: no per-app sidebar material override", not overrides)

print("FAILURES:", fails if fails else "none")
sys.exit(1 if fails else 0)
