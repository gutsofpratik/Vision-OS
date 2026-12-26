#!/usr/bin/env python3
# batch922: Testing batch918 Clock findings F1-F10 static guards.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
q = (root / "apps/glass-clock/qml/Main.qml").read_text()
checks = []
def ck(name, cond): checks.append((name, bool(cond)))
# F1 alarm row keyboard/AT/right-click
ck("F1 alarm row focusable+keys+AT+right", "id: alarmRow" in q and "alarmRow.activeFocus" in q
   and "Accessible.onPressAction: win.openEditor(alarmRow.modelData" in q
   and "Qt.RightButton" in q)
# F2 modal scrim, mode closes popovers, focus restore, Tab trap
ck("F2 editor scrim+setMode+restore+trap", "id: editorScrim" in q and "function setMode" in q
   and "function closeEditor" in q and "returnFocus" in q and "function trapTab" in q)
# F3 zero/overflow/confirm-new
ck("F3 timer zero hint+carry+confirm", "timerZeroHint" in q and "function normalizeTimerFields" in q
   and "confirmNewTimer" in q and "top: 999" in q)
# F4 banner alert/Esc/own sound
ck("F4 banner alert+esc+own-sound", "Accessible.AlertMessage" in q and "dismissBanner" in q
   and "bannerIsAlarm ? Clock.stopAlarmSound() : Clock.stopTimerSound()" in q)
# F5 every Text PlainText
texts = len(re.findall(r"(?<![A-Za-z])Text \{", q))
plain = q.count("textFormat: Text.PlainText")
ck(f"F5 PlainText all Text ({plain}/{texts})", texts > 0 and plain >= texts)
# F6 add-city hint/arrows/added static
ck("F6 hint+arrows+added-static", "Type at least 2 characters" in q and "suggHighlight" in q
   and "Keys.onDownPressed" in q and "Accessible.StaticText" in q)
# F7 RTL/first-day/locale time
ck("F7 mirroring+firstDay+localeTime", "LayoutMirroring.enabled" in q
   and "firstDayOfWeek" in q and "function fmtClock" in q and "timeFormat(Locale.ShortFormat)" in q)
# F8 popovers menuGlass, map alpha follows glassAlpha, no panelColor/solid map
ck("F8 menuGlass+map alpha", "Theme.panelColor" not in q and q.count("Theme.menuGlass") >= 4
   and "glassAlpha" in q.split("id: worldMap")[1].split("Flickable")[0])
# F9 label clamp/flip/crowd-skip + local duplicate refused in UI
ck("F9 label clamp+local dup", "labelW" in q and "placedLabels" in q
   and "Clock.localZoneName()" in q and "isLocal" in q)
# F10 AT elapsed/remaining, Resume name, 2px rings, no dead ternary
ck("F10 AT+Resume+2px", "Elapsed %1" in q and "Remaining %1" in q
   and 'qsTr("Resume")' in q.split("Accessible.name: win.timerRunning")[-1]
   and "activeFocus ? 1 : 1" not in q)
fails = [n for n, ok in checks if not ok]
for n, ok in checks: print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
