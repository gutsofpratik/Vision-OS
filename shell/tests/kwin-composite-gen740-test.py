#!/usr/bin/env python3
"""Gen740 KWin composite/watchdog root harness.

Gate FAIL (vm-gate7): desktop cursor frozen, CC arrow
expanded nothing, Esc lag, storm black ageMs 155 s,
watchdog tick 1-3 CPU-s despite file proof, apps
desktop-only no sidebar.

Roots pinned here:
 * watchdog hot path spawns NOTHING (date/mkdir/pgrep/
   rm/cat/systemctl were 2-6 execs/tick; under TCG
   that is the measured 1-3 CPU-s). Stub PATH counts
   every external; scenarios must log zero calls.
 * wallpaper/welcome alpha-0 format (opaque region),
   lock keeps alpha (opacity fade).
 * present proof damages menubar only, not wallpaper.
 * CC arrow expands without an available radio.
 * GlassWindow transitions instant on software.
 * shell panel entrance durations snap on software.
 * glass-session VM stand-down: extra effects,
   AnimationDurationFactor=0, no-3D 30 fps cap.
"""
import os, pathlib, re, subprocess, tempfile, time

ROOT = pathlib.Path(__file__).resolve().parents[2]
WD = ROOT / "shell/data/systemd/glass-greeter-watchdog"
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)

def read(rel):
    return (ROOT / rel).read_text()

EXTERNALS = ["date", "mkdir", "rm", "cat", "pgrep",
             "systemctl", "loginctl", "awk", "cut",
             "logger", "journalctl", "dirname", "tail",
             "sleep", "chvt", "getent", "grep", "sed"]

BTIME = 1700000000
UPTIME = 10000
NOW = BTIME + UPTIME

def make_proc(d, procs):
    """procs: list of (pid, comm, uid, start_ticks)."""
    proc = pathlib.Path(d, "proc"); proc.mkdir()
    (proc / "uptime").write_text(f"{UPTIME}.00 1.00\n")
    (proc / "stat").write_text(f"cpu 1 2 3\nbtime {BTIME}\n")
    for pid, comm, uid, start in procs:
        pd = proc / str(pid); pd.mkdir()
        (pd / "comm").write_text(comm + "\n")
        (pd / "status").write_text(
            f"Name:\t{comm}\nUid:\t{uid}\t{uid}\t{uid}\t{uid}\n")
        rest = ["S"] + ["0"] * 18 + [str(start)]
        (pd / "stat").write_text(
            f"{pid} ({comm}) " + " ".join(rest) + "\n")
    passwd = pathlib.Path(d, "passwd")
    passwd.write_text("root:x:0:0::/root:/bin/sh\n"
                      "sddm:x:961:961::/var/lib/sddm:/bin/false\n"
                      "moo:x:1000:1000::/home/moo:/bin/bash\n")
    return proc, passwd

def run(sessions, procs, heartbeat=None, state_files=None,
        age_env=None):
    d = tempfile.mkdtemp()
    bindir = pathlib.Path(d, "bin"); bindir.mkdir()
    calls = pathlib.Path(d, "calls"); calls.write_text("")
    for name in EXTERNALS:
        f = bindir / name
        f.write_text('#!/bin/sh\necho "%s $*" >> "$CALLS"\n'
                     'exit 0\n' % name)
        f.chmod(0o755)
    proc, passwd = make_proc(d, procs)
    sess = pathlib.Path(d, "sessions"); sess.mkdir()
    for sid, body in sessions.items():
        (sess / sid).write_text(body)
    state = pathlib.Path(d, "state"); state.mkdir()
    for k, v in (state_files or {}).items():
        (state / k).write_text(str(v))
    env = {
        "PATH": str(bindir),
        "CALLS": str(calls),
        "GLASS_WD_TEST_HARNESS": "1",
        "GLASS_WD_STATE": str(state),
        "GLASS_WD_CONF": str(pathlib.Path(d, "conf.d/zzzz.conf")),
        "GLASS_WD_TTY": str(pathlib.Path(d, "tty1")),
        "GLASS_WD_LOG": str(pathlib.Path(d, "wd.log")),
        "GLASS_WD_SESSIONS_DIR": str(sess),
        "GLASS_WD_PROC_DIR": str(proc),
        "GLASS_WD_PASSWD": str(passwd),
    }
    if heartbeat is not None:
        hb = pathlib.Path(d, "glass-shell.heartbeat")
        hb.write_text(heartbeat)
        env["GLASS_WD_HEARTBEAT"] = str(hb)
    if age_env is not None:
        env["GLASS_WD_SDDM_AGE_SEC"] = str(age_env)
    r = subprocess.run(["/bin/sh", str(WD)], env=env,
                       capture_output=True, text=True)
    return r, calls.read_text(), state

GREETER_SESS = {"c1": "TYPE=wayland\nSEAT=seat0\n"
                      "STATE=active\nREMOTE=0\nCLASS=greeter\n"}
USER_SESS = {"2": "TYPE=wayland\nSEAT=seat0\n"
                  "STATE=active\nREMOTE=0\nCLASS=user\n"}
TTY_SESS = {"3": "TYPE=tty\nSEAT=seat0\n"
                 "STATE=active\nREMOTE=0\nCLASS=user\n"}
SDDM = (400, "sddm", 0, (UPTIME - 500) * 100)
# Real comm: sddm-greeter-qt6 truncated to 15 chars
# (gen741: the fictional "sddm-greeter" fixture masked
# the watchdog's exact-match false negative).
GREETER = (433, "sddm-greeter-qt", 961, (UPTIME - 400) * 100)
KWIN = (383, "kwin_wayland", 961, (UPTIME - 400) * 100)
SHELL = (1392, "glass-shell", 1000, (UPTIME - 300) * 100)

# 1. Heartbeat fresh (logged in, GUI ticking): zero spawns.
r, calls, _ = run(USER_SESS, [SDDM, SHELL],
                  heartbeat=f"{os.getpid()} {NOW} 1 3\n")
check("heartbeat-fresh zero spawns", calls == "")
check("heartbeat-fresh rc0", r.returncode == 0)

# 2. Heartbeat stale -> file proof user session: zero spawns
#    (was date+mkdir+pgrep+rm).
r, calls, _ = run(USER_SESS, [SDDM, SHELL],
                  heartbeat=f"{os.getpid()} {NOW - 3600} 1 3\n")
check("user-session file proof zero spawns", calls == "")

# 3. Greeter healthy: zero spawns (was date+mkdir+pgrep x4
#    +cat), healthy-since written with btime-derived now.
r, calls, state = run(GREETER_SESS, [SDDM, GREETER, KWIN])
check("greeter healthy zero spawns", calls == "")
check("healthy-since = btime+uptime",
      (state / "healthy-since").read_text().strip() == str(NOW))

# 4. Greeter spawn-proof but young sddm (age from /proc
#    start tick, no systemctl): floor exit, zero spawns.
young = (400, "sddm", 0, (UPTIME - 30) * 100)
user_mgr = (410, "systemd", 961, (UPTIME - 29) * 100)
r, calls, _ = run(GREETER_SESS, [young, user_mgr])
check("spawn-proof young floor zero spawns", calls == "")

# 5. TTY user stands down: zero spawns, no restart/chvt.
r, calls, _ = run(TTY_SESS, [SDDM])
check("tty stand-down zero spawns", calls == "")

# 6. Daemon-only sddm, old (age from proc tick): stage 0
#    still acts -- spawns allowed only here.
r, calls, state = run(GREETER_SESS, [SDDM])
check("daemon-only old restarts sddm",
      "systemctl restart sddm" in calls)
check("stage advanced", (state / "stage").read_text().strip() == "1")

# 7. Timing: 100 heartbeat-fresh ticks, host wall.
d = tempfile.mkdtemp()
proc, passwd = make_proc(d, [SDDM, SHELL])
sess = pathlib.Path(d, "sessions"); sess.mkdir()
(sess / "2").write_text(USER_SESS["2"])
state = pathlib.Path(d, "state"); state.mkdir()
hb = pathlib.Path(d, "hb"); hb.write_text(f"{os.getpid()} {NOW} 1 3\n")
env = {"PATH": "/usr/bin:/bin", "GLASS_WD_TEST_HARNESS": "1",
       "GLASS_WD_STATE": str(state),
       "GLASS_WD_CONF": str(pathlib.Path(d, "c.conf")),
       "GLASS_WD_TTY": str(pathlib.Path(d, "tty")),
       "GLASS_WD_LOG": str(pathlib.Path(d, "log")),
       "GLASS_WD_SESSIONS_DIR": str(sess),
       "GLASS_WD_PROC_DIR": str(proc),
       "GLASS_WD_PASSWD": str(passwd),
       "GLASS_WD_HEARTBEAT": str(hb)}
t = time.perf_counter()
for _ in range(100):
    subprocess.run(["/bin/sh", str(WD)], env=env,
                   capture_output=True)
per_tick_ms = (time.perf_counter() - t) / 100 * 1000
print(f"watchdog tick host: {per_tick_ms:.2f} ms/tick "
      f"(sh startup only, zero spawns)")
check("tick < 20ms host", per_tick_ms < 20)

# Static roots.
sh = read("shell/src/surfacehost.cpp")
check("opaque format wallpaper+welcome",
      'QLatin1String("wallpaper")' in sh
      and 'QLatin1String("welcome")' in sh
      and "setAlphaBufferSize(0)" in sh)
check("lock keeps alpha (no opaque lock)",
      'QLatin1String("lock")' not in sh.split(
          "setAlphaBufferSize(0)")[0].rsplit("if (name ==", 1)[-1])
main = read("shell/src/main.cpp")
check("proof damages menubar only",
      'QLatin1String(cs->name)' in main
      and 'QLatin1String("menubar")' in main)
cc = read("shell/qml/ControlCentre.qml")
check("cc live drops available",
      "readonly property bool live: tile.presented\n"
      "            && !win.editing" in cc)
check("cc activate gates available",
      "if (!tile.live || !tile.available) return" in cc)
gw = read("apps/glass-ui/qml/GlassWindow.qml")
check("glasswindow software instant transitions",
      gw.count("win._hwGraphics") >= 6
      and "|| !win._hwGraphics" in gw)
theme = read("shell/qml/Theme.qml")
check("panel durations snap on software",
      "panelInMs: reduceMotion || softwareGlass ? 0" in theme
      and "cascadeMs: reduceMotion || softwareGlass ? 0" in theme)
sess_sh = read("profile/airootfs/usr/local/bin/glass-session")
for key in ["dialogparentEnabled", "loginEnabled",
            "logoutEnabled", "squashEnabled",
            "screenedgeEnabled", "thumbnailasideEnabled",
            "windowgeometryEnabled", "highlightwindowEnabled"]:
    check(f"session disables {key}", key in sess_sh)
check("animation factor 0 on VM",
      "glass_kwinrc_set KDE AnimationDurationFactor 0" in sess_sh)
check("no-3D 30fps cap",
      "glass_kwinrc_set Compositing MaxFPS 30" in sess_sh)
svc = read("shell/data/systemd/glass-greeter-watchdog.service")
check("watchdog deprioritised", "Nice=10" in svc
      and "CPUWeight=10" in svc)
_pr = re.search(r"^pkgrel=(\d+)", read("packaging/glass-shell/PKGBUILD"), re.M)
_prs = re.search(r"pkgrel = (\d+)", read("packaging/glass-shell/.SRCINFO"))
check("pkgrel >=303 (303 gen741 watchdog-regression)", bool(_pr and _prs)
      and int(_pr.group(1)) >= 303 and _pr.group(1) == _prs.group(1))
check("pkgrel glass-ui 104",
      "pkgrel=104" in read("packaging/glass-ui/PKGBUILD")
      and "pkgrel = 104" in read("packaging/glass-ui/.SRCINFO"))

print(f"{n - len(fails)}/{n} passed")
raise SystemExit(1 if fails else 0)
