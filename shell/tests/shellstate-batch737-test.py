#!/usr/bin/env python3
"""batch737: ShellState F1-F10 (Testing batch734). Static guards."""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []
def check(name, cond):
    if not cond:
        fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()
s = read("shell/qml/ShellState.qml")
# F1 lock/closeOverlays cancels drag + pendings + guard
check("F1 closeOverlays ends drag", "endDockDrag(false, -9999, -9999)" in s)
check("F1 closeOverlays clears pendings",
      'pendingSearchText = ""' in s and 'pendingCcView = ""' in s)
check("F1 lock clears guard", "_outsideClosedId = \"\"" in s)
# F2 guard invalidation + pending only after accept
check("F2 openSearchWithText helper", "function openSearchWithText" in s)
check("F2 toggle returns bool", "function togglePanel(id)" in s and "return true" in s)
# F3 validation
check("F3 known panels", "function isKnownPanel" in s and "isKnownPanel(id)" in s)
check("F3 known owners", "function isKnownOwner" in s)
check("F3 known cc views", "function isKnownCcView" in s)
# F4 clamp/skip/RTL
check("F4 no wrap", "% order.length" not in s)
check("F4 widgets skip", "widgetsEnabled" in s)
check("F4 RTL invert", "layoutDirection" in s)
# F5 reset on panel change, validate before arm
check("F5 reset on change", "on_OpenPanelChanged" in s)
check("F5 validate before accum", "isKnownPanel(openPanel)" in s
      and s.index("isKnownPanel(openPanel)") < s.index("swipeAccum += deltaX"))
# F6 drag validation
check("F6 refuse active/locked/empty/nonfinite",
      "dockDragActive || locked" in s and "isFinite(gx)" in s)
dock = read("shell/qml/Dock.qml")
check("F6 encodeURI icon", "encodeURI(ShellState.dockDragIcon)" in dock)
check("F6 grapheme initial", "codePointAt(0)" in dock
      and "dockDragName.charAt(0)" not in dock)
# F7 AT checked
mb = read("shell/qml/MenuBar.qml")
for name in ["searchOpen", "controlCentreOpen", "widgetsOpen",
             "accessibilityOpen", "notificationsOpen"]:
    check(f"F7 checked {name}",
          f"Accessible.checked: ShellState.{name}" in mb)
check("F7 checkable", mb.count("Accessible.checkable: true") >= 5)
# F8 readonly + entry points, no direct writers
check("F8 readonly state",
      "readonly property string openPanel" in s
      and "readonly property bool locked" in s
      and "readonly property string overlayOwner" in s
      and "readonly property string systemDialogAction" in s)
check("F8 entry points", "function forceUnlock" in s
      and "function recoverLock" in s and "function qaLock" in s)
import subprocess
out = subprocess.run(["grep", "-rn",
    r"ShellState\.\(locked\|openPanel\|overlayOwner\|systemDialogAction\) *=[^=]",
    "--include=*.qml", "."], cwd=ROOT, capture_output=True, text=True).stdout
check("F8 no direct writers", out.strip() == "")
# F9 recheck + notify panel
check("F9 claim recheck", "owner changed under" in s)
check("F9 notify panel family", 'closeOverlayRequested("panel")' in s)
# F10 closeTopmost routed from Esc
check("F10 closeTopmost", "function closeTopmost" in s)
for f in ["AccessibilityPanel", "NotificationCentre", "WidgetsPanel",
          "Launcher", "ControlCentre"]:
    check(f"F10 esc {f}", "closeTopmost" in read(f"shell/qml/{f}.qml"))
print(f"\n{len(fails)} failure(s)" if fails else "\nall batch737 checks pass")
sys.exit(1 if fails else 0)
