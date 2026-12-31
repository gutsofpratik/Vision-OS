#!/usr/bin/env python3
"""Dec 30 compat lane: upstream-update survival gaps only.

Chrome/Chromium must not draw its own frame (KWin server
decoration owns buttons), manual pacman core/driver updates
must drop restart-needed (libalpm hook), core_versions must
cover the driver/session stack, Settings async pane
incubation must be ticked before first expose, and the
Calendar/Translate icon aliases must stay mac/generic
(never Google / black-fade locale tile). Working surfaces
(kwinrulesrc server rule, panel stagger, lazy Settings
preload) are asserted unchanged, not redesigned.
"""
import json
import os
import subprocess
import tempfile

ROOT = os.path.join(os.path.dirname(__file__), "..", "..")
failures = []
count = 0


def check(name, cond):
    global count
    count += 1
    print(("PASS " if cond else "FAIL ") + name)
    if not cond:
        failures.append(name)


def read(rel):
    with open(os.path.join(ROOT, rel)) as f:
        return f.read()


# --- Chrome/Chromium system title bar (4 pref files) ---
for rel in (
        "profile/airootfs/etc/chromium/initial_preferences",
        "profile/airootfs/etc/chromium/master_preferences",
        "profile/airootfs/etc/opt/chrome/initial_preferences",
        "profile/airootfs/etc/opt/chrome/master_preferences"):
    try:
        data = json.loads(read(rel))
        ok = data["browser"]["custom_chrome_frame"] is False
    except Exception:
        ok = False
    check(f"{rel} custom_chrome_frame=false", ok)

rules = read("profile/airootfs/etc/xdg/kwinrulesrc")
check("foreign server decoration rule active",
      "\ndecorationpolicy=server\n" in rules)
check("first-party none rule active",
      "\ndecorationpolicy=none\n" in rules)
check("no active client-preference rule",
      "\ndecorationpolicy=client-preference" not in rules)
check("no retired csd rule section",
      "\n[vision-csd-browser-shadow]" not in rules)
check("foreign rule generic exclusion (no browser list)",
      "wmclass=^(?!org\\\\.glassos\\\\.).+" in rules)
kwinrc = read("profile/airootfs/etc/xdg/kwinrc")
check("VisionGlass decoration selected",
      "library=org.glassos.visionglass" in kwinrc)
check("ButtonsOnLeft XIA", "ButtonsOnLeft=XIA" in kwinrc)
check("ButtonsOnRight empty", "ButtonsOnRight=\n" in kwinrc)
check("maximised keeps titlebar",
      "BorderlessMaximizedWindows=false" in kwinrc)
for rel in ("profile/airootfs/etc/xdg/gtk-3.0/settings.ini",
            "profile/airootfs/etc/xdg/gtk-4.0/settings.ini"):
    check(f"{rel} GTK CSD buttons emptied",
          "gtk-decoration-layout=:" in read(rel))
ff = json.loads(read(
    "profile/airootfs/etc/firefox/policies/policies.json"))
prefs = ff["policies"]["Preferences"]
check("Firefox system title bar default",
      prefs["browser.tabs.inTitlebar"]["Value"] == 0)
check("Firefox non-native buttons off",
      prefs["widget.gtk.non-native-titlebar-buttons.enabled"]
      ["Value"] is False)

# --- core_versions + hook cover driver/session stack ---
au = read("shell/data/systemd/glass-auto-update")
hook = read("shell/data/systemd/glass-core-update.hook")
core = ["kwin", "qt6-base", "qt6-declarative", "qt6-wayland",
        "wayland", "mesa", "libdrm", "vulkan-icd-loader",
        "linux", "linux-firmware", "nvidia-utils",
        "layer-shell-qt", "kdecoration", "libinput"]
for pkg in core:
    check(f"core_versions covers {pkg}", pkg in au)
    check(f"hook targets {pkg}", f"Target = {pkg}\n" in hook)
check("hook post-transaction",
      "When = PostTransaction" in hook)
check("hook exec mark-restart",
      "Exec = /usr/lib/glassos/glass-auto-update mark-restart"
      in hook)
check("hook install+upgrade",
      "Operation = Install" in hook
      and "Operation = Upgrade" in hook)
check("cmake installs hook",
      "glass-core-update.hook" in read("shell/CMakeLists.txt")
      and "/usr/share/libalpm/hooks"
      in read("shell/CMakeLists.txt"))
check("mark-restart mode present", '"mark-restart"' in au)
check("mark-restart refuses symlink marker",
      au.count('! -L "$RESTART_MARKER"') >= 2)

# functional: mark-restart drops marker, exit 0, idempotent
with tempfile.TemporaryDirectory() as tmp:
    marker = os.path.join(tmp, "run", "restart-needed")
    env = dict(os.environ, GLASS_AUTO_UPDATE_TEST_HARNESS="1",
               GLASS_RESTART_MARKER=marker)
    script = os.path.join(
        ROOT, "shell/data/systemd/glass-auto-update")
    for i in (1, 2):
        r = subprocess.run(["bash", script, "mark-restart"],
                           env=env, capture_output=True,
                           text=True, timeout=30)
        check(f"mark-restart run{i} rc0", r.returncode == 0)
    check("marker content core-update",
          open(marker).read() == "core-update\n")
    check("marker mode 644",
          oct(os.stat(marker).st_mode)[-3:] == "644")
    # symlink marker refused: target untouched
    target = os.path.join(tmp, "victim")
    open(target, "w").write("keep\n")
    os.remove(marker)
    os.symlink(target, marker)
    r = subprocess.run(["bash", script, "mark-restart"],
                       env=env, capture_output=True,
                       text=True, timeout=30)
    check("symlink marker rc0 (never fail transaction)",
          r.returncode == 0)
    check("symlink target untouched",
          open(target).read() == "keep\n")
    r = subprocess.run(["bash", script, "bogus-mode"],
                       env=env, capture_output=True,
                       text=True, timeout=30)
    check("unknown mode still rc2", r.returncode == 2)

# --- Settings late open: incubation ticked, lazy kept ---
smain = read("apps/glass-settings/src/main.cpp")
check("settings incubation controller installed",
      "setIncubationController(&incubationController)" in smain)
check("settings incubation bounded slice",
      "incubateFor(4)" in smain and "timer.setInterval(4)" in smain)
check("settings controller before engine.load",
      smain.index("setIncubationController")
      < smain.index("engine.load("))
sqml = read("apps/glass-settings/qml/Main.qml")
check("settings wanted pane async (unchanged)",
      sqml.count("asynchronous: true") == 4)
check("settings preload stagger kept",
      "parent.preload === 0 ? 350 : 650" in sqml)
check("settings shellPainted fallback kept",
      "interval: 1200" in sqml)

# --- staggered/lazy shell startup unchanged ---
mainqml = read("shell/qml/Main.qml")
check("panel queue one-at-a-time kept",
      "_panelQueueTimer" in mainqml
      and "Component.Asynchronous" in mainqml)
check("panel order kept", '"controlcentre"' in mainqml)
check("panel fallback force kept", "interval: 5000" in mainqml)

# --- Calendar mac icon / Translate no black fade ---
aliases = read("assets/icon-theme-src/aliases.tsv")
check("Calendar -> apps/calendar (mac page, not Google)",
      "org.glassos.Calendar\tapps/calendar\n" in aliases)
check("Translate -> apps/gtranslator",
      "org.glassos.Translate\tapps/gtranslator\n" in aliases)
check("no google-calendar alias target",
      "google-calendar" not in "\n".join(
          l for l in aliases.splitlines()
          if not l.startswith("#")))
check("no locale black-fade alias target",
      "preferences-desktop-locale" not in "\n".join(
          l for l in aliases.splitlines()
          if not l.startswith("#")))

# --- pkgrel bumps agree ---
for pkg, rel in (("glass-shell", "308"),
                 ("glass-settings", "151")):
    check(f"{pkg} pkgrel {rel}",
          f"pkgrel={rel}" in read(
              f"packaging/{pkg}/PKGBUILD")
          and f"pkgrel = {rel}" in read(
              f"packaging/{pkg}/.SRCINFO"))

print(f"{count} checks, {len(failures)} failures")
raise SystemExit(1 if failures else 0)
