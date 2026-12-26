#!/usr/bin/env python3
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[2]
lock = (root/"shell/qml/LockScreen.qml").read_text()
state = (root/"shell/qml/ShellState.qml").read_text()
checks = [
 ("F1 shared lock state in ShellState", all(s in state for s in ["lockAttempts","lockError","lockMoreOpen","lockConfirmAction"]) and "ShellState.lockAttempts" in lock),
 ("F1 focus/shortcuts primary only", "isPrimary" in lock),
 ("F2 light clock ink + Clock field", "win.light" in lock.split("clockInk")[1][:600] and 'saverStyle === "Clock"' in lock.split("color:")[1][:200]),
 ("F2 sheen instantiated", lock.count("LockGlassSheen {") >= 3),
 ("F3 narrow guards + elide/wrap caps", "win.width >= 860" in lock and "elide: Text.ElideRight" in lock and "Math.min(errText.implicitWidth + 28" in lock),
 ("F4 power blocked while auth/session", "System.sessionActionPending" in lock and "authBusy" in lock),
 ("F4 auth-unavailable focus", "moreStop.forceActiveFocus()" in lock),
 ("F5 attempts reset + throttle, name typo no attempt", "lockAttempts = 0" in lock and "retryAt" in lock),
 ("F6 Esc layers + arrows + chevron tab", "ShellState.lockConfirmAction = \"\"" in lock and "Keys.onDownPressed" in lock and "submitButton" in lock and "activeFocusOnTab: ShellState.locked && password.text" in lock),
 ("F7 dedupe/body-only/AT privacy", "count" in lock.split("refreshNotifs")[1][:900] and '"Notification from "' in lock),
 ("F9 announce/desc + fade ghost gated", "Accessible.description" in lock and "enabled: ShellState.locked" in lock),
 ("F10 RTL/margins/caps-name/RM animated", "LayoutMirroring.enabled" in lock and "noteCaps(event)" in lock and "autoPlayAnimated && win.visible && !win.reduceMotion" in lock),
 ("batch887 marker", "batch887" in lock),
]
fails=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
