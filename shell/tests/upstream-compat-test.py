#!/usr/bin/env python3
"""Upstream-compat guard (Pratik Dec 26 2026: after a
Linux/driver/KWin update, mouse dead, click crashes).

Functional: glass-session with fake kwin/stamps proves
the ABI guard disables mismatched C++ plugins before
KWin starts, restores them when a rebuild matches, and
never touches a matching session. Structural: effect
package has no upper kwin pin (pacman wedge), stamps
ship, auto-update drops restart-needed on core change,
shell refuses fresh plugin loads while it is pending,
Main.qml load failure degrades to the fallback surface,
startup probes are staggered.
"""
import os
import subprocess
import tempfile

ROOT = os.path.join(os.path.dirname(__file__), "..", "..")
SESS = os.path.join(
    ROOT, "profile/airootfs/usr/local/bin/glass-session")
failures = []


def check(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond:
        failures.append(name)


def read(rel):
    with open(os.path.join(ROOT, rel)) as f:
        return f.read()


def run_session(tmp, kwin_ver, kdeco_ver, effect_stamp,
                deco_stamp, kwinrc_seed=""):
    home = os.path.join(tmp, "home")
    bindir = os.path.join(tmp, "bin")
    stamps = os.path.join(tmp, "stamps")
    for d in (home, bindir, stamps,
              os.path.join(home, ".config")):
        os.makedirs(d, exist_ok=True)
    for name, body in (
            ("kwin_wayland", "exit 0\n"),
            ("glass-shell", "exit 0\n"),
            ("konsole", "exit 0\n"),
            ("systemctl", "exit 0\n"),
            ("dbus-update-activation-environment",
             "exit 0\n")):
        p = os.path.join(bindir, name)
        with open(p, "w") as f:
            f.write("#!/bin/sh\n" + body)
        os.chmod(p, 0o755)
    sup = os.path.join(tmp, "supervisor")
    with open(sup, "w") as f:
        f.write("#!/bin/sh\nexit 0\n")
    os.chmod(sup, 0o755)
    effect_so = os.path.join(tmp, "glass.so")
    open(effect_so, "w").close()
    if effect_stamp is not None:
        with open(os.path.join(
                stamps, "kwin-effect-glass.abi"), "w") as f:
            f.write(effect_stamp + "\n")
    if deco_stamp is not None:
        with open(os.path.join(
                stamps, "visionglass-decoration.abi"),
                "w") as f:
            f.write(deco_stamp + "\n")
    kwinrc = os.path.join(home, ".config/kwinrc")
    if kwinrc_seed:
        with open(kwinrc, "w") as f:
            f.write(kwinrc_seed)
    env = dict(os.environ)
    env.update({
        "HOME": home,
        "PATH": bindir + ":/usr/bin:/bin",
        "GLASS_SESSION_TEST_HARNESS": "1",
        "GLASS_SUPERVISOR_BIN": sup,
        "GLASS_COMPAT_STAMP_DIR": stamps,
        "GLASS_EFFECT_SO": effect_so,
        "GLASS_KWIN_VERSION": kwin_ver,
        "GLASS_KDECORATION_VERSION": kdeco_ver,
        "XDG_CONFIG_HOME": os.path.join(home, ".config"),
        "XDG_STATE_HOME": os.path.join(home, ".local/state"),
    })
    r = subprocess.run(["bash", SESS], env=env,
                       capture_output=True, text=True,
                       timeout=30)
    rc_text = ""
    if os.path.exists(kwinrc):
        rc_text = open(kwinrc).read()
    marker = os.path.join(
        home, ".local/state/glass-compat-disabled")
    return r, rc_text, marker


# 1. KWin minor bump, stale effect stamp: glass off,
#    decoration untouched (stamp matches), marker set.
with tempfile.TemporaryDirectory() as tmp:
    r, rc, marker = run_session(tmp, "6.9", "6.8", "6.8", "6.8")
    check("kwin bump disables glass effect",
          "glassEnabled=false" in rc)
    check("matching decoration untouched",
          "org.kde.breeze" not in rc)
    check("marker records glass",
          os.path.exists(marker)
          and "glass" in open(marker).read())

# 2. Rebuilt effect matches again: guard re-enables and
#    clears its marker (seed kwinrc from case 1 shape).
with tempfile.TemporaryDirectory() as tmp:
    home = os.path.join(tmp, "home")
    os.makedirs(os.path.join(home, ".local/state"),
                exist_ok=True)
    with open(os.path.join(
            home, ".local/state/glass-compat-disabled"),
            "w") as f:
        f.write(" glass decoration\n")
    r, rc, marker = run_session(
        tmp, "6.9", "6.9", "6.9", "6.9",
        kwinrc_seed="[Plugins]\nglassEnabled=false\n"
                    "[org.kde.kdecoration2]\n"
                    "library=org.kde.breeze\n")
    check("matched rebuild re-enables glass",
          "glassEnabled=true" in rc)
    check("matched rebuild restores decoration",
          "library=org.glassos.visionglass" in rc)
    check("marker cleared after restore",
          not os.path.exists(marker))

# 3. Matching session: kwinrc not rewritten with disables.
with tempfile.TemporaryDirectory() as tmp:
    r, rc, marker = run_session(tmp, "6.8", "6.8", "6.8", "6.8")
    check("matching session untouched",
          "glassEnabled=false" not in rc
          and not os.path.exists(marker))

# 4. No stamp (pre-guard package) = unknown ABI: off.
with tempfile.TemporaryDirectory() as tmp:
    r, rc, marker = run_session(tmp, "6.8", "6.8", None, "6.8")
    check("missing stamp disables glass (unknown ABI)",
          "glassEnabled=false" in rc)

# 5. KWin major bump: scripted plugins off, Overview on.
with tempfile.TemporaryDirectory() as tmp:
    r, rc, marker = run_session(tmp, "7.0", "6.8", "7.0", "6.8")
    check("kwin major disables scripted plugins",
          "glass-mission-controlEnabled=false" in rc
          and "glass-tile-managerEnabled=false" in rc
          and "overviewEnabled=true" in rc)

# 6. Auto-update: core version change drops the
#    restart-needed marker; no change, no marker.
def run_auto(tmp, before, after):
    fake = os.path.join(tmp, "pacman")
    state = os.path.join(tmp, "ver")
    with open(state, "w") as f:
        f.write(before)
    with open(fake, "w") as f:
        f.write("#!/bin/bash\n"
                "if [ \"$1\" = \"-Q\" ]; then "
                "cat \"" + state + "\"; exit 0; fi\n"
                "printf '%s' \"" + after + "\" > \""
                + state + "\"\n"
                "exit 0\n")
    os.chmod(fake, 0o755)
    mirror = os.path.join(tmp, "mirrorlist")
    with open(mirror, "w") as f:
        f.write("Server = https://example.invalid/$repo\n")
    env = dict(os.environ)
    env.update({
        "GLASS_AUTO_UPDATE_TEST_HARNESS": "1",
        "GLASS_DB_LOCK": os.path.join(tmp, "db.lck"),
        "GLASS_AUTO_UPDATE_STATUS_DIR": os.path.join(tmp, "st"),
        "GLASS_AUTO_UPDATE_LOCK": os.path.join(tmp, "own.lock"),
        "GLASS_PACMAN": fake,
        "GLASS_SNAPPER": os.path.join(tmp, "no-snapper"),
        "GLASS_MIRRORLIST": mirror,
        "GLASS_REFLECTOR": os.path.join(tmp, "no-reflector"),
        "GLASS_RESTART_MARKER": os.path.join(
            tmp, "run/glassos/restart-needed"),
    })
    subprocess.run(
        ["bash", os.path.join(
            ROOT, "shell/data/systemd/glass-auto-update"),
         "install"], env=env, capture_output=True,
        text=True, timeout=30)
    return env["GLASS_RESTART_MARKER"]


with tempfile.TemporaryDirectory() as tmp:
    marker = run_auto(tmp, "kwin 6.8.4-1\n", "kwin 6.9.0-1\n")
    check("core change drops restart-needed marker",
          os.path.exists(marker))
with tempfile.TemporaryDirectory() as tmp:
    marker = run_auto(tmp, "kwin 6.8.4-1\n", "kwin 6.8.4-1\n")
    check("no core change, no marker",
          not os.path.exists(marker))

# Structural guards.
effect_pkg = read("packaging/kwin-effect-glass/PKGBUILD")
check("effect package has no upper kwin pin",
      not any(l.startswith("depends=") and "kwin<" in l
              for l in effect_pkg.splitlines())
      and "kwin-effect-glass.abi" in effect_pkg)
shell_pkg = read("packaging/glass-shell/PKGBUILD")
check("shell package ships decoration ABI stamp",
      "visionglass-decoration.abi" in shell_pkg)
auto = read("shell/data/systemd/glass-auto-update")
check("auto-update marks restart on core change",
      "core_versions" in auto
      and "RESTART_MARKER" in auto)
main = read("shell/src/main.cpp")
check("fallback surface on Main.qml failure",
      "degraded fallback surface" in main
      and "fallbackLocked" in main
      and "GLASS_SHELL_START_MS" in main)
sysctl = read("shell/src/systemcontroller.cpp")
check("mission load deferred while core update pending",
      "coreUpdatePending" in sysctl)
prefs = read("shell/src/shellprefs.h")
check("kwin reconfigure skipped while core update pending",
      "coreUpdatePending" in prefs)
check("startup stagger: apps scan + mpris deferred",
      "singleShot(1500" in read("shell/src/appsmodel.cpp")
      and "singleShot(4000" in read("shell/src/mpris.cpp"))
sup = read("profile/airootfs/usr/local/bin/glass-session-shell")
check("startup stagger: autostart target delayed",
      "sleep 5" in sup and "glass-session.target" in sup)

raise SystemExit(1 if failures else 0)
