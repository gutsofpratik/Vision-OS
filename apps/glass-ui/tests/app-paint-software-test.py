#!/usr/bin/env python3
"""App-window paint on software/VM (gen746 screenshot run:
Desktop/CC/Spotlight painted, most app windows never did).
Shell Theme snapped entrance durations to 0 on softwareGlass
in gen740; apps Theme never did, so every internal app
transition animated full-window software repaints behind
KWin llvmpipe. Guard: software durations are 0, GL values
unchanged, GlassWindow publishes the graphics truth, springs
settle instantly on software."""
import pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (ROOT / p).read_text(errors="ignore")
fails = []
def ck(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok: fails.append(name)

T = read("apps/glass-ui/qml/Theme.qml")
W = read("apps/glass-ui/qml/GlassWindow.qml")
S = read("apps/glass-ui/qml/GlassSpring.qml")

ck("Theme.softwareGlass exists, defaults off (GL unchanged)",
   "property bool softwareGlass: false" in T)
for token, gl in [("sidebarAnimMs", "240"), ("paneMs", "70"),
                  ("dialogInMs", "110"), ("dialogOutMs", "70"),
                  ("sheetInMs", "110"), ("sheetOutMs", "70"),
                  ("popoverInMs", "90"), ("popoverOutMs", "60"),
                  ("menuInMs", "70"), ("menuOutMs", "50"),
                  ("backdropMs", "60"), ("springMs", "190"),
                  ("fadeMs", "70"), ("sidebarFadeMs", "110")]:
    m = re.search(r"readonly property int " + token + r": ([^\n]+)", T)
    ck(f"{token} snaps to 0 on software, GL keeps {gl}",
       bool(m) and "softwareGlass" in m.group(1)
       and "? 0" in m.group(1) and gl in m.group(1))
ck("GlassWindow publishes software truth from GraphicsInfo gate",
   "if (!hw) Theme.softwareGlass = true" in W
   and "GraphicsInfo.Software" in W)
ck("entrance/exit stay instant on software (gen740 gate kept)",
   W.count("!win._hwGraphics") >= 2)
ck("springs settle instantly on software like Reduce Motion",
   "spring.reduceMotion || Theme.softwareGlass" in S)
ck("no software stand-down leaks into colours/geometry tokens",
   "softwareGlass" not in T.split("property bool softwareGlass")[1]
   .split("sidebarAnimMs")[0].replace(
       "snap to 0 below, mirroring shell Theme gen740. On the", ""))

print(f"{'FAIL' if fails else 'PASS'} app-paint-software "
      f"({len(fails)} failures)")
sys.exit(1 if fails else 0)
