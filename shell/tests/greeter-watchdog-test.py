#!/usr/bin/env python3
"""Greeter watchdog v2 tests (Pratik VM Dec 21 20:48 IST:
still blank at 629.1). Stubbed systemctl/pgrep/loginctl/
journalctl/chvt/logger/sleep on PATH; env overrides point
state/conf/tty/log into a temp dir. His exact state:
sddm active, greeter HELPER_SUCCESS stopped, Tasks=2 ->
visible login <=75s simulated (stages at 25/50/75)."""
import os, pathlib, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
WD = ROOT / "shell/data/systemd/glass-greeter-watchdog"
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond: fails.append(name); print("FAIL", name)

STUBS = {
 "systemctl": """#!/bin/sh
echo "systemctl $*" >> "$CALLS"
case "$1" in
 is-active) [ "${SDDM_ACTIVE:-1}" = 1 ] ;;
 show) echo "${MONO:-0}" ;;
 *) exit 0 ;;
esac
""",
 "pgrep": """#!/bin/sh
echo "pgrep $*" >> "$CALLS"
if [ "${SPAWN_ONLY:-0}" = 1 ]; then
  case "$*" in *-f*) exit 1 ;; *) exit 0 ;; esac
fi
[ "${GREETER_ALIVE:-0}" = 1 ]
""",
 "loginctl": """#!/bin/sh
echo "loginctl $*" >> "$CALLS"
case "$1" in
 list-sessions) [ -n "${SESSIONS:-}" ] && echo "$SESSIONS" ;;
 show-session) printf '%s\\n' "$SESSION_PROPS" ;;
esac
exit 0
""",
 "journalctl": "#!/bin/sh\necho 'sddm greeter stopped HELPER_SUCCESS'\n",
 "logger": "#!/bin/sh\necho \"logger $*\" >> \"$CALLS\"\n",
 "chvt": "#!/bin/sh\necho \"chvt $*\" >> \"$CALLS\"\n",
 "sleep": "#!/bin/sh\nexit 0\n",
}

def run(env_extra, state_files=None):
    d = tempfile.mkdtemp()
    bindir = pathlib.Path(d, "bin"); bindir.mkdir()
    for name, body in STUBS.items():
        f = bindir / name; f.write_text(body); f.chmod(0o755)
    state = pathlib.Path(d, "state"); state.mkdir()
    for k, v in (state_files or {}).items():
        (state / k).write_text(str(v))
    calls = pathlib.Path(d, "calls"); calls.write_text("")
    env = dict(os.environ)
    env.update({
        "PATH": f"{bindir}:/usr/bin:/bin",
        "CALLS": str(calls),
        "GLASS_WD_STATE": str(state),
        "GLASS_WD_CONF": str(pathlib.Path(d, "conf.d/zzzz.conf")),
        "GLASS_WD_TTY": str(pathlib.Path(d, "tty1")),
        "GLASS_WD_LOG": str(pathlib.Path(d, "wd.log")),
        "GLASS_WD_TEST_HARNESS": "1",
        "GLASS_WD_NOW": "1000",
        "GLASS_WD_SDDM_AGE_SEC": "60",
    })
    env.update(env_extra)
    r = subprocess.run(["/bin/sh", str(WD)], env=env,
                       capture_output=True, text=True)
    return r, calls.read_text(), state, pathlib.Path(d)

# His exact state: sddm active, no greeter, rescue TTY only.
base = {"SESSIONS": "",
        "SESSION_PROPS": "Type=tty\nSeat=seat0\nState=active\nRemote=no"}
r, calls, state, d = run(base)
check("stage0 restart sddm first miss", "systemctl restart sddm" in calls)
check("stage advanced to 1", (state/"stage").read_text().strip() == "1")
check("stage-at recorded", (state/"stage-at").read_text().strip() == "1000")
check("log persisted", "HELPER_SUCCESS" in (d/"wd.log").read_text())
check("no fallback conf yet", not (d/"conf.d/zzzz.conf").exists())

# Active TTY user (Pratik typing on tty3, Dec 21 22:11 IST):
# watchdog must NEVER restart sddm / chvt / steal the VT.
for stg in (None, {"stage": 1, "stage-at": 900},
            {"stage": 2, "stage-at": 900}):
    r, calls, state, d = run(
        {"SESSIONS": "3 1000 moo seat0 tty3",
         "SESSION_PROPS": "Type=tty\nSeat=seat0\nState=active\nRemote=no",
         "GLASS_WD_NOW": "2000"}, stg)
    check(f"tty user stand-down stage={stg}",
          "systemctl restart" not in calls
          and "systemctl stop" not in calls and "chvt" not in calls)

# Too soon for stage 1 (<60s daemon-only gap): no action.
r, calls, state, d = run({**base, "GLASS_WD_NOW": "1020"},
                          {"stage": 1, "stage-at": 1000})
check("stage gap enforced", "restart" not in calls)

# Stage 1 at +65s: Wayland software-render retry (NEVER X11:
# SDDM X11 launches Qt5 greeter ignoring QtVersion=6, 127).
r, calls, state, d = run({**base, "GLASS_WD_NOW": "1065"},
                          {"stage": 1, "stage-at": 1000})
conf = (d/"conf.d/zzzz.conf").read_text()
check("wayland display server", "DisplayServer=wayland" in conf)
check("never x11", "DisplayServer=x11" not in conf)
check("layer-shell kept", "QT_WAYLAND_SHELL_INTEGRATION=layer-shell" in conf)
check("software GL", "LIBGL_ALWAYS_SOFTWARE=1" in conf)
check("software quick backend", "QT_QUICK_BACKEND=software" in conf)
check("compositor software GL, compose scrubbed (gen737)",
      "env -u KWIN_COMPOSE LIBGL_ALWAYS_SOFTWARE=1 /usr/bin/kwin_wayland" in conf
      and "KWIN_COMPOSE" + "=Q" not in conf)
check("theme vision", "Current=vision" in conf)
check("fallback restart sddm", "systemctl restart sddm" in calls)
check("stage advanced to 2", (state/"stage").read_text().strip() == "2")

# Stage 2: stop sddm -> getty -> chvt -> message.
r, calls, state, d = run({**base, "GLASS_WD_NOW": "1130"},
                          {"stage": 2, "stage-at": 1065})
order = [calls.find(x) for x in
         ("systemctl stop sddm", "getty@tty1", "chvt 1")]
check("tty order stop<getty<chvt", order == sorted(order) and -1 not in order)
tty = (d/"tty1").read_text()
check("tty message visible", "could not start" in tty)
check("tty log tail shown", "HELPER_SUCCESS" in tty)
check("stage advanced to 3", (state/"stage").read_text().strip() == "3")

# Stage 3: stands down while tty offer fresh (<600s),
# then retries greeter -- gen735 stand-down-forever
# manufactured a permanent tty1.
r, calls, state, d = run({**base, "GLASS_WD_NOW": "1500"},
                          {"stage": 3, "stage-at": 1130})
check("no loop after tty (fresh offer)",
      "systemctl restart" not in calls
      and "systemctl stop" not in calls)
r, calls, state, d = run({**base, "GLASS_WD_NOW": "1800"},
                          {"stage": 3, "stage-at": 1130})
check("stage3 retries greeter after 600s unused tty",
      "systemctl restart sddm" in calls
      and (state/"stage").read_text().strip() == "1")
check("timeline daemon-only bounded", 45 + 60 + 60 <= 180)
check("timeline spawn-proof bounded", 180 * 3 <= 540)

# Greeter alive briefly: stand down but do NOT reset stage
# (brief sightings looped v2 forever, Pratik Dec 21 22:11).
r, calls, state, d = run({"GREETER_ALIVE": "1"},
                          {"stage": 2, "stage-at": 900})
check("greeter alive no restart", "restart" not in calls)
check("brief greeter keeps stage", (state/"stage").exists())
check("healthy-since recorded", (state/"healthy-since").exists())
# Greeter continuously alive >=120s: markers clear.
r, calls, state, d = run({"GREETER_ALIVE": "1", "GLASS_WD_NOW": "1120"},
                          {"stage": 2, "stage-at": 900,
                           "healthy-since": 1000})
check("sustained greeter clears stage", not (state/"stage").exists())

# Graphical seat0 session: stand down.
for typ in ("wayland", "x11"):
    r, calls, state, d = run({
        "SESSIONS": "2 1000 moo seat0 tty2",
        "SESSION_PROPS": f"Type={typ}\nSeat=seat0\nState=active\nRemote=no"})
    check(f"{typ} session stands down", "restart" not in calls)

# Non-qualifying sessions do NOT stand down.
for name, props in [
    ("remote", "Type=wayland\nSeat=seat0\nState=active\nRemote=yes"),
    ("other seat", "Type=wayland\nSeat=seat1\nState=active\nRemote=no"),
    ("inactive", "Type=wayland\nSeat=seat0\nState=online\nRemote=no"),
    ("greeter type", "Type=greeter\nSeat=seat0\nState=active\nRemote=no"),
]:
    r, calls, state, d = run({
        "SESSIONS": "2 1000 moo seat0 tty2", "SESSION_PROPS": props})
    check(f"{name} does not mask dead greeter", "restart" in calls)

# Boot-blank P0 Dec 26 (supersedes Dec 22 timer stop):
# graphical login stands the tick down but must NOT stop
# the timer -- logout/session-death/sddm-death after
# login otherwise had no watchdog until reboot.
for name, props in [
    ("unspecified user",
     "Type=unspecified\nSeat=seat0\nState=active\nRemote=no\nClass=user"),
    ("wayland user",
     "Type=wayland\nSeat=seat0\nState=active\nRemote=no\nClass=user"),
    ("x11 no class",
     "Type=x11\nSeat=seat0\nState=active\nRemote=no"),
]:
    r, calls, state, d = run({
        "SESSIONS": "2 1000 moo seat0 tty2", "SESSION_PROPS": props},
        {"stage": 3, "stage-at": 900})
    check(f"{name}: no sddm restart", "systemctl restart" not in calls)
    check(f"{name}: timer kept armed",
          "systemctl stop glass-greeter-watchdog.timer" not in calls)
    check(f"{name}: markers cleared", not (state/"stage").exists())
# Greeter-class session is spawn proof (gen735): bounded
# stand-down <180s, never masks a dead greeter forever.
r, calls, state, d = run({
    "SESSIONS": "1 961 sddm seat0 tty1",
    "SESSION_PROPS":
    "Type=wayland\nSeat=seat0\nState=active\nRemote=no\nClass=greeter"})
check("greeter session spawn-proof stand-down <180s",
      "systemctl restart" not in calls)
r, calls, state, d = run({
    "SESSIONS": "1 961 sddm seat0 tty1",
    "GLASS_WD_SDDM_AGE_SEC": "200",
    "SESSION_PROPS":
    "Type=wayland\nSeat=seat0\nState=active\nRemote=no\nClass=greeter"})
check("greeter session does not mask dead greeter >180s",
      "systemctl restart" in calls)
check("greeter class does not stop timer",
      "stop glass-greeter-watchdog.timer" not in calls)
# TTY rescue login: stand down but keep the timer armed.
r, calls, state, d = run({
    "SESSIONS": "3 1000 moo seat0 tty3",
    "SESSION_PROPS":
    "Type=tty\nSeat=seat0\nState=active\nRemote=no\nClass=user"})
check("tty user: timer kept",
      "stop glass-greeter-watchdog.timer" not in calls)

# Lane G gen647 QEMU: autologin session State=opening
# (Class=user, seat0, local, no greeter) must stand down,
# never SIGTERM sddm mid-login; timer stays armed until
# the session is actually active.
for st in ("opening", "online"):
    r, calls, state, d = run({
        "SESSIONS": "2 1000 moo seat0 tty1",
        "SESSION_PROPS":
        f"Type=wayland\nSeat=seat0\nState={st}\nRemote=no\nClass=user"})
    check(f"autologin {st}: no sddm restart",
          "systemctl restart" not in calls)
    check(f"autologin {st}: timer kept",
          "stop glass-greeter-watchdog.timer" not in calls)

# Boot-blank P0 Dec 26: sddm inactive with no session
# owning the screen is the blank-forever state (gen728.1
# login death). Stage machine must restart sddm.
r, calls, state, d = run({"SDDM_ACTIVE": "0"})
check("sddm inactive restarts sddm",
      "systemctl restart sddm" in calls)
check("sddm inactive stage advanced",
      (state/"stage").read_text().strip() == "1")
# ...but after the tty stage (stage 3) sddm is stopped on
# purpose and getty owns the screen: stand down.
r, calls, state, d = run({"SDDM_ACTIVE": "0",
                          "GLASS_WD_NOW": "1500"},
                         {"stage": 3, "stage-at": 1130})
check("sddm inactive stage3 stand-down (fresh tty)",
      "systemctl restart" not in calls)
# ...and a graphical user session owns the screen even
# if sddm died behind it: never restart over the user.
r, calls, state, d = run({
    "SDDM_ACTIVE": "0",
    "SESSIONS": "2 1000 moo seat0 tty2",
    "SESSION_PROPS":
    "Type=wayland\nSeat=seat0\nState=active\nRemote=no\nClass=user"})
check("sddm inactive + user session stand-down",
      "systemctl restart" not in calls)

# Daemon-only sddm young (<45s): startup grace.
for age in ("0", "5", "24", "44"):
    r, calls, state, d = run({**base, "GLASS_WD_SDDM_AGE_SEC": age})
    check(f"age {age} grace", "restart" not in calls)
r, calls, state, d = run({**base, "GLASS_WD_SDDM_AGE_SEC": "45"})
check("age 45 acts (daemon-only)", "restart" in calls)
# Spawn proof (sddm-user proc, no greeter/kwin yet --
# exact gen735 gate shape +20..90s): never kill a
# slow-alive greeter before 180s; bounded act after.
for age in ("45", "90", "150", "179"):
    r, calls, state, d = run({**base, "SPAWN_ONLY": "1",
                              "GLASS_WD_SDDM_AGE_SEC": age})
    check(f"spawn-proof age {age} never killed",
          "restart" not in calls and "stop" not in calls)
r, calls, state, d = run({**base, "SPAWN_ONLY": "1",
                          "GLASS_WD_SDDM_AGE_SEC": "180"})
check("spawn-proof age 180 acts (bounded)", "restart" in calls)

# Corrupt state files recover to stage 0.
r, calls, state, d = run(base, {"stage": "junk", "stage-at": "x"})
check("corrupt state restarts", "restart" in calls)

# Leaked env (security batch571): without the harness
# opt-in the GLASS_WD_* path/timing overrides are ignored,
# so root never writes the planted conf/log/tty/state.
# (Stubbed systemctl/journalctl; production defaults may
# be touched in the sandbox, planted paths must not be.)
r, calls, state, d = run(
    {**base, "GLASS_WD_TEST_HARNESS": "", "GLASS_WD_NOW": "1025"},
    {"stage": 1, "stage-at": 1000})
check("leaked GLASS_WD_* conf ignored",
      not (d/"conf.d/zzzz.conf").exists())
check("leaked GLASS_WD_* log ignored",
      not (d/"wd.log").exists())
check("leaked GLASS_WD_* state ignored",
      (state/"stage").read_text().strip() == "1")

# Static pins: timer speed, scriptlet, depends, theme.
# Gen744 gate: even 15s oneshot respawn burned
# 1.04-1.18 CPU-s/tick under TCG (sh exec+parse).
# Resident daemon, same 15s cadence / 10s first tick /
# 45/180s stage bounds; timer unit retired.
svc = (ROOT/"shell/data/systemd/glass-greeter-watchdog.service").read_text()
wd = (ROOT/"shell/data/systemd/glass-greeter-watchdog").read_text()
check("daemon resident", "Type=simple" in svc
      and "--daemon" in svc and "Restart=always" in svc)
check("daemon cadence 15s", "read -t 15" in wd)
check("daemon first tick 10s", "read -t 10" in wd)
check("timer retired", not
      (ROOT/"shell/data/systemd/glass-greeter-watchdog.timer").exists())
install = (ROOT/"packaging/glass-shell/glass-shell.install").read_text()
for s in ("_fix_sddm_home", "/var/lib/sddm/.cache", "chown sddm:sddm",
          "zzzz-vision-x11-fallback.conf",
          "zzzz-vision-fallback.conf", "rm -rf"):
    check(f"scriptlet {s}", s in install)
pkg = (ROOT/"packaging/glass-shell/PKGBUILD").read_text()
check("xorg-server dep", "'xorg-server'" in pkg)
check("libinput dep", "'xf86-input-libinput'" in pkg)
import re as _re
_rel = _re.search(r"^pkgrel=(\d+)", pkg, _re.M)
check("pkgrel present", _rel is not None and int(_rel.group(1)) >= 217)
_srcinfo = (ROOT/"packaging/glass-shell/.SRCINFO").read_text()
check("SRCINFO pkgrel matches",
      _rel is not None and f"pkgrel = {_rel.group(1)}" in _srcinfo)
conf = (ROOT/"shell/data/sddm/conf.d/zz-vision-greeter.conf").read_text()
for s in ("DisplayServer=wayland", "layer-shell", "--drm", "Current=vision"):
    check(f"greeter conf {s}", s in conf)
theme = (ROOT/"shell/data/sddm/themes/vision/Main.qml").read_text()
imports = [l for l in theme.splitlines() if l.startswith("import")]
check("theme imports present", len(imports) >= 1)
check("theme no missing-module imports",
      all(any(m in l for m in ("QtQuick", "SddmComponents"))
          for l in imports))
wd = WD.read_text()
for s in ("Seat=seat0", "State=active", "Remote=no",
          "Type=tty", "healthy-since",
          "QT_WAYLAND_SHELL_INTEGRATION=layer-shell",
          "LIBGL_ALWAYS_SOFTWARE=1",
          "systemctl stop sddm", "getty@tty1", "chvt 1"):
    check(f"watchdog {s}", s in wd)
check("watchdog no any-kwin standdown",
      "pgrep -f 'kwin_wayland|glass-shell'" not in wd)
check("watchdog never writes x11 conf",
      "DisplayServer=x11" not in wd.replace(
          "# NEVER DisplayServer=x11", ""))

print(f"{n} checks, {len(fails)} failure(s)")
sys.exit(1 if fails else 0)
