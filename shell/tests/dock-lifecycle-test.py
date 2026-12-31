#!/usr/bin/env python3
"""Dock/app-lifecycle guards (Pratik Dec 23 2026).

Pins the behaviours behind: Quit/Hide missing on just-opened
apps, duplicate recent icons, unpinned icons kept after
close, window previews, resident reopen, unprompted polkit
prompt, first-open content stuck.
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []


def check(cond, name):
    print(("ok - " if cond else "FAIL - ") + name)
    if not cond:
        fails.append(name)


def read(rel):
    return (ROOT / rel).read_text(errors="replace")


dock = read("shell/qml/Dock.qml")
apps = read("shell/src/appsmodel.cpp")
focused = read("shell/src/focusedapp.cpp")
reporter = read("shell/data/kwin/glass-focus-reporter/contents/code/main.js")
resident = read("common/glassresident.h")
polkit = read("shell/src/polkitagent.cpp")
settings = read("apps/glass-settings/src/settingsbackend.cpp")
settings_qml = read("apps/glass-settings/qml/Main.qml")

check('"Hide " + win.contextLabel' in dock, "menu has Hide row")
check('"Quit " + win.contextLabel' in dock, "menu has Quit row")
check("Apps.isRunningApp(exec)" in dock,
      "menu running state checked fresh at right-click")
check('win.execBin(win.contextExec) !== "glass-files"' in dock,
      "Files fixed check compares bin, not bare exec")
check("appIndexForExec" in apps, "canonical app identity resolver")
check("pickedIdx" in apps, "dock picks deduped by app index")
check("Unpinned apps show ONLY while running" in apps,
      "unpinned icon leaves dock on close")
check("Quit is the real close" in apps,
      "quit removes recent icon")
check("QTimer::singleShot(450" in apps,
      "running re-checked shortly after launch")
check("kwinWindowVerb" in apps and "hideApp" in apps
      and "raiseApp" in apps, "hide/raise window verbs exist")
check("SetWindowList" in focused and "focusWindow" in focused
      and "closeWindow" in focused, "window list + preview actions")
check("reportWindowList" in reporter, "reporter publishes windows")
check("Show All Windows" in dock and "previewPanel" in dock,
      "dock window previews UI")
check("forwardToResident" in resident and "QEvent::Close" in resident,
      "resident close-to-background + forward reopen")
for app in ("glass-installer", "glass-screenshot",
            "glass-camera", "glass-recorder", "glass-mirror"):
    check(app in resident, f"resident opt-out {app}")
mains = list((ROOT / "apps").glob("*/src/main.cpp"))
wired = [m for m in mains if "GlassResident::install" in m.read_text()]
check(len(wired) == len(mains) and len(mains) >= 30,
      f"resident wired into all app mains ({len(wired)}/{len(mains)})")
check_body = settings.split("void SettingsBackend::checkSystemUpdates()", 1)[1].split(
    "void SettingsBackend::applySystemUpdates()", 1)[0]
check('QStringLiteral("-Qu")' in check_body
      and 'QStringLiteral("pkexec")' not in check_body,
      "update check never pkexecs")
check("pkexec\", {pac, QStringLiteral(\"-Qu\")" not in settings
      and 'pkexec"),\n                {pac' not in settings,
      "no pkexec pacman -Qu fallback")
check("m_action" in polkit and "actionId" in polkit,
      "polkit dialog names command + journals prompt")
check("shellPainted = true" in settings_qml
      and "interval: 1200" in settings_qml,
      "settings content load has paint fallback")

print(f"{'FAIL' if fails else 'PASS'}: {len(fails)} failures")
sys.exit(1 if fails else 0)
