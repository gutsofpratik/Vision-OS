#!/usr/bin/env python3
"""Overlay present-watch guards (Dec 27 2026 gen731.1 P0).

VM repro: shell self-exited rc=1 under overlays. Root D0:
overlay state read via singletonInstance(qmlTypeId(...))
failed every tick (type id -1), so overlayOpen was always
false; exposed=0 is normal painted layer-shell state, and
no-swap + none-exposed stalls remapped under open overlays
then exit(1)ed. Pin: direct singleton handoff, every
overlay family's window truth, stand-down clears banked
state, no present-watch exit, proof forces damage, present
file exposes noneExposedStalls + overlay.
"""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
main = (ROOT / "shell/src/main.cpp").read_text()
mainqml = (ROOT / "shell/qml/Main.qml").read_text()
watch = main.split("Present watch (panel rebuild")[1].split(
    "presentWatch.start()")[0]
fails = []
def ck(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)
ck("no broken singleton lookup", "engine.singletonInstance" not in main)
ck("singleton handoff in Main.qml",
   "presentWatchShellState: ShellState" in mainqml
   and "presentWatchFocusedApp: FocusedApp" in mainqml)
ck("assert/log once", "present-watch overlay truth" in watch)
for fam in ('"systemDialogAction"', '"tileMenuOpen"',
            '"search"', '"launcher"', '"controlcentre"',
            '"notifications"', '"widgets"', '"accessibility"',
            '"systemdialog"', '"tilemenu"', '"openMenu"',
            '"keyboardHold"', '"contextName"', '"deskCtxOpen"',
            '"viewOptionsOpen"', '"deskMenuPath"'):
    ck(f"overlay truth covers {fam}", fam in watch)
ck("stand-down clears banked stalls+proof",
   "if (locked)" in watch and "if (overlayOpen)" in watch
   and watch.count("presentStalls = 0") >= 2
   and "noneExposedStalls = 0" in watch
   and "cs->proofMs = 0" in watch)
ck("swap answering clears stalls", "newest > lastSeenSwapMs" in watch)
# Gen743 supersedes the absolute never-exit / no-hide
# pins: both levers now exist ONLY behind
# presentBlackStallStage (120 s cycle / 240 s restart,
# proof+reconfigure unanswered, overlay/locked/fullscreen
# return before the branch). Exactly one exit, one hide.
ck("present-watch exits only at black-stall stage 2",
   watch.count("QCoreApplication::exit") == 1
   and "blackStage == 2" in watch
   and "RestartShell" not in watch)
ck("exposed=0: hide/show only at black-stall stage 1 (gen735/743)",
   'remapBudgeted("no core surface exposed")' not in watch
   and watch.count("cs->w->hide()") == 1
   and "blackStage == 1" in watch)
ck("remap budgeted", "lastRemapMs < 60000" in watch)
ck("proof forces content damage",
   main.count("contentItem()->update()") >= 2)
ck("present file noneExposedStalls+overlay",
   "noneExposedStalls=" in watch and "overlay=" in watch)
ck("panel watchdog reconfigures (gen735)", "reconfigureFrame" in mainqml)
print(f"{'FAIL' if fails else 'ok'} overlay-present-watch {len(fails)} failures")
sys.exit(1 if fails else 0)
