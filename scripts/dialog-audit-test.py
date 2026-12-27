#!/usr/bin/env python3
"""Dialog audit guard (Pratik Dec 23: all dialogue Mac).

Pins the dialog inventory in docs/DIALOGS.md: every modal
surface uses the GlassDialog/GlassAlert/GlassSheet grammar
(Inter, stacked pills, no "!" disc), the shell power/logout
alert exists and is wired, and no new stock dialog sneaks in.
Known gaps are allowlisted exactly: 13 FileDialog sites in
6 apps (compat-dialogs lane; + Mirroring send-file, Dec 23) and glass-text QPrintDialog.
A new stock site fails here until it is redesigned or the
inventory is updated deliberately.
"""
import glob
import re
import sys

fails = []
checks = 0


def check(name, ok):
    global checks
    checks += 1
    if not ok:
        fails.append(name)


def read(path):
    with open(path, errors="ignore") as f:
        return f.read()


qml = sorted(glob.glob("apps/**/*.qml", recursive=True)
             + glob.glob("shell/**/*.qml", recursive=True))
cpp = sorted(glob.glob("apps/**/*.cpp", recursive=True)
             + glob.glob("shell/**/*.cpp", recursive=True)
             + glob.glob("apps/**/*.h", recursive=True)
             + glob.glob("shell/**/*.h", recursive=True))
texts = {f: read(f) for f in qml + cpp}

# 1. No stock message/input/colour/font dialogs anywhere.
for name in ["QMessageBox", "QInputDialog", "QColorDialog",
             "QFontDialog", "MessageDialog", "ColorDialog",
             "FontDialog"]:
    hits = [f for f, t in texts.items()
            if re.search(r"\b" + name + r"\b", t)
            and "/tests/" not in f]
    check(f"no stock {name} ({hits})", not hits)

# 2. Print dialog: exactly the one known glass-text gap.
hits = [f for f, t in texts.items() if "QPrintDialog" in t
        and "/tests/" not in f]
check(f"QPrintDialog only glass-text gap ({hits})",
      set(hits) <= {"apps/glass-text/src/backend.cpp",
                    "apps/glass-text/src/main.cpp"})

# 3. FileDialog: exactly the 13 known sites in 6 apps.
fd = {f: len(re.findall(r"\bFileDialog\s*\{", t))
      for f, t in texts.items() if f.endswith(".qml")}
fd = {f: n for f, n in fd.items() if n}
check(f"FileDialog sites == 13 known ({fd})",
      sum(fd.values()) == 13 and len(fd) == 6)

# 4. No deprecated "!" glyph disc on any dialog.
hits = [f for f, t in texts.items() if 'glyph: "!"' in t]
check(f'no glyph "!" disc ({hits})', not hits)

# 5. Glass dialog components exist with the Mac grammar.
gd = read("apps/glass-ui/qml/GlassDialog.qml")
for token in ["Theme.backdrop", "Theme.panelColor",
              "Theme.radiusDialog", "Theme.alertButtonH",
              "font.family: Theme.font", "Font.DemiBold",
              'sequence: "Escape"']:
    check(f"GlassDialog has {token}", token in gd)
gs = read("apps/glass-ui/qml/GlassSheet.qml")
for token in ["Theme.backdrop", "Theme.sheetPanel",
              'Keys.onEscapePressed']:
    check(f"GlassSheet has {token}", token in gs)

# 6. Dialog usage floor (inventory counts, Dec 23; GlassPopover
# floor corrected 9->8, the 8 real sites are the full inventory).
for name, floor in [("GlassDialog", 29), ("GlassAlert", 10),
                    ("GlassSheet", 42), ("GlassContextMenu", 40),
                    ("GlassPopover", 8)]:
    n = sum(len(re.findall(r"\b" + name + r"\s*\{", t))
            for f, t in texts.items()
            if f.endswith(".qml")
            and f"glass-ui/qml/{name}" not in f)
    check(f"{name} sites >= {floor} (got {n})", n >= floor)

# 7. Shell system dialog: exists, Mac grammar, wired.
sd = read("shell/qml/SystemDialog.qml")
for token in ['objectName: "systemdialog"', "font.family: Theme.font",
              "secondsLeft", "System.sessionAction",
              "ShellState.requestLock", 'sequence: "Escape"',
              "Automatic login is on",
              "height: 34; radius: 17"]:
    check(f"SystemDialog has {token}", token in sd)
# Dec 26 (Pratik 22:02 IST): shutdown/restart dialog carries
# NO Vision logo (hello + About only) -- pin its absence.
check("SystemDialog no VisionLogo (Dec 26)", "VisionLogo" not in sd)
check("SystemDialog no stock font",
      "SF Pro" not in sd and "Noto Sans" not in sd)
state = read("shell/qml/ShellState.qml")
for token in ["systemDialogAction", "requestSystemDialog",
              "closeSystemDialog"]:
    check(f"ShellState has {token}", token in state)
main = read("shell/qml/Main.qml")
check("Main instantiates SystemDialog persistently",
      "SystemDialog { id: systemDialog }" in main)
check("Main drives dialog imperatively",
      "onSystemDialogActionChanged" in main
      and "systemDialog.show()" in main)
menu = read("shell/qml/MenuBar.qml")
check("MenuBar opens system dialog",
      "ShellState.requestSystemDialog(action)" in menu)
check("MenuBar inline Confirm rows gone",
      "Confirm Restart" not in menu
      and "Confirm Shut Down" not in menu
      and "confirmAction" not in menu)
host = read("shell/src/surfacehost.cpp")
check("surfacehost full-output systemdialog",
      '"systemdialog"' in host)
surfaces = read("shell/src/surfaces.h")
check("surfaces Exclusive keys for systemdialog",
      'u"systemdialog"' in surfaces)
cmake = read("shell/CMakeLists.txt")
check("CMake ships SystemDialog.qml",
      "qml/SystemDialog.qml" in cmake)

# 8. Archive hand-rolled dialogs follow GlassDialog grammar:
# plain icon (no disc), stacked full-width pills.
arc = read("apps/glass-archive/qml/Main.qml")
check("archive no icon disc", "dangerFill" not in arc)
check("archive stacked pills",
      arc.count("height: Theme.alertButtonH") >= 5)
check("archive destructive red-on-grey",
      "labelColor: Theme.danger" in arc)

# 9. Every dialog-bearing QML names Inter via Theme.font
# (app default also Inter; explicit keeps menus/dialogs exact).
for f, t in texts.items():
    if f.endswith(".qml") and "glass-ui/qml/" not in f and re.search(
            r"\b(GlassDialog|GlassAlert|GlassSheet)\s*\{", t):
        check(f"{f} dialog file uses Theme.font",
              "Theme.font" in t or "GlassUI" in t)

# 10. Inventory doc present and names the known gaps.
doc = read("docs/DIALOGS.md")
for token in ["SystemDialog", "FileDialog", "QPrintDialog",
              "GlassDialog", "polkit"]:
    check(f"DIALOGS.md mentions {token}", token in doc)

print(f"dialog-audit: {checks - len(fails)}/{checks} checks passed")
for f in fails:
    print("FAIL:", f)
sys.exit(1 if fails else 0)
