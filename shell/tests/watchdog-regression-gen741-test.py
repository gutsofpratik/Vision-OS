#!/usr/bin/env python3
"""Gen741 watchdog-regression harness.

Gate FAIL (vm-gate8): watchdog killed a visibly painted
greeter 183s after sddm start, 4 logins failed, desktop
only with watchdog stopped; Esc did not close CC/Spotlight,
desktop click did not dismiss; 40-click storm black by
click 20, ageMs 143.7s; watchdog tick 1.0-1.5 CPU-s.

Roots pinned here:
 * Greeter binary is sddm-greeter-qt6; kernel comm is
   truncated to 15 chars ("sddm-greeter-qt"), so the
   watchdog's exact "sddm-greeter" comm match NEVER
   fired, healthy never latched, and the 180s spawn-proof
   floor expiry restarted a painted greeter. The gen740
   harness fixture used the fictional comm, so it passed.
 * CPU: /proc scan ran BEFORE the logind session
   stand-down and never broke early, reading comm (and
   status, until an sddm-uid proc turned up in
   lexicographic glob order) for every pid every tick,
   logged-in included. FIFO filler procs prove the scan
   is not reached (user session) / breaks early (greeter).
 * Esc/dismiss: panels were KeyboardInteractivityOnDemand
   and dismiss relied on activation transitions
   (requestActivate from another surface is deniable by
   KWin; a panel that never activated never deactivates,
   and WindowShortcut Esc never fires). Panels are now
   Exclusive while open; Search gains the Escape Shortcut
   every other panel already had.
 * Storm black persistence: present proof was one-shot
   (proofMs latch); a lost/coalesced proof was never
   re-driven until the 90s remap. Proof damage now
   re-issues past the deadline, menubar-only, keeping
   the original proofMs escalation clock.
"""
import os, pathlib, re, subprocess, tempfile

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

def make_proc(d, procs, fifo_pid=None):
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
    if fifo_pid is not None:
        pd = proc / str(fifo_pid); pd.mkdir()
        os.mkfifo(pd / "comm")
        (pd / "status").write_text("Name:\tfiller\nUid:\t0\n")
    passwd = pathlib.Path(d, "passwd")
    passwd.write_text("root:x:0:0::/root:/bin/sh\n"
                      "sddm:x:969:969::/var/lib/sddm:/bin/false\n"
                      "moo:x:1000:1000::/home/moo:/bin/bash\n")
    return proc, passwd

def run(sessions, procs, heartbeat=None, fifo_pid=None):
    d = tempfile.mkdtemp()
    bindir = pathlib.Path(d, "bin"); bindir.mkdir()
    calls = pathlib.Path(d, "calls"); calls.write_text("")
    for name in EXTERNALS:
        f = bindir / name
        f.write_text('#!/bin/sh\necho "%s $*" >> "$CALLS"\n'
                     'exit 0\n' % name)
        f.chmod(0o755)
    proc, passwd = make_proc(d, procs, fifo_pid)
    sess = pathlib.Path(d, "sessions"); sess.mkdir()
    for sid, body in sessions.items():
        (sess / sid).write_text(body)
    state = pathlib.Path(d, "state"); state.mkdir()
    env = {
        "PATH": str(bindir), "CALLS": str(calls),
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
    try:
        r = subprocess.run(["/bin/sh", str(WD)], env=env,
                           capture_output=True, text=True,
                           timeout=5)
        timed_out = False
    except subprocess.TimeoutExpired:
        r, timed_out = None, True
    return r, calls.read_text(), state, timed_out

GREETER_SESS = {"c1": "TYPE=wayland\nSEAT=seat0\n"
                      "STATE=active\nREMOTE=0\nCLASS=greeter\n"}
GREETER_CLOSING = {"c1": "TYPE=wayland\nSEAT=seat0\n"
                         "STATE=closing\nREMOTE=0\nCLASS=greeter\n"}
USER_SESS = {"2": "TYPE=wayland\nSEAT=seat0\n"
                  "STATE=active\nREMOTE=0\nCLASS=user\n"}
SDDM = (400, "sddm", 0, (UPTIME - 500) * 100)
# Real comm: /usr/bin/sddm-greeter-qt6 truncated to 15.
GREETER = (433, "sddm-greeter-qt", 969, (UPTIME - 400) * 100)
KWIN = (383, "kwin_wayland", 969, (UPTIME - 400) * 100)
SHELL = (1392, "glass-shell", 1000, (UPTIME - 300) * 100)

# 1. Painted greeter, real truncated comm, sddm age 500s
#    (past the 180s floor): must NOT restart. Gen741
#    restarted at 183s exactly here.
r, calls, state, to = run(GREETER_SESS, [SDDM, GREETER, KWIN])
check("real greeter comm: no restart",
      not to and "systemctl restart" not in calls)
check("real greeter comm: healthy latched",
      (state / "healthy-since").exists())

# 2. Future greeter rename: active greeter session + kwin
#    is healthy even if comm is unrecognised.
renamed = (433, "vision-greeter", 969, (UPTIME - 400) * 100)
r, calls, state, to = run(GREETER_SESS, [SDDM, renamed, KWIN])
check("renamed greeter + active session: no restart",
      not to and "systemctl restart" not in calls)

# 3. Greeter session closing + kwin only, old sddm: the
#    session-active guard must not mask a dead greeter.
r, calls, state, to = run(GREETER_CLOSING, [SDDM, KWIN])
check("closing greeter session still recovers",
      not to and "systemctl restart sddm" in calls)

# 4. Daemon-only old sddm still recovers (stage 0).
r, calls, state, to = run(GREETER_SESS, [SDDM])
check("daemon-only old restarts",
      not to and "systemctl restart sddm" in calls)

# 5. CPU: logged-in, heartbeat stale -> session stand-down
#    BEFORE any /proc scan. FIFO comm would block a scan.
r, calls, state, to = run(
    USER_SESS, [SDDM, SHELL],
    heartbeat=f"{os.getpid()} {NOW - 3600} 1 3\n",
    fifo_pid=9999)
check("user session: no proc scan (FIFO untouched)",
      not to and calls == "")

# 6. CPU: greeter healthy -> scan breaks once sddm +
#    greeter + kwin are proven; FIFO filler never read.
r, calls, state, to = run(GREETER_SESS, [SDDM, GREETER, KWIN],
                          fifo_pid=9999)
check("greeter scan breaks early (FIFO untouched)",
      not to and calls == "")

# Static roots: Esc/dismiss.
surfaces = read("shell/src/surfaces.h")
check("panels exclusive while open",
      "KeyboardMode::Exclusive" in surfaces
      and "controlcentre" in surfaces)
host = read("shell/src/surfacehost.cpp")
check("watcher handles bool open property",
      "toBool()" in host)
main = read("shell/src/main.cpp")
check("main watches panel openChanged",
      "openChanged" in main)
search = read("shell/qml/SearchOverlay.qml")
check("search escape shortcut backstop",
      'Shortcut { sequence: "Escape"; enabled: win.open'
      in search)
consumer = read("shell/tests/consumer-test.cpp")
check("consumer pins panel exclusive-open",
      "panel open takes keys exclusively" in consumer)

# Static roots: storm proof re-issue, menubar-only proofMs.
check("proof re-issues past deadline",
      "proofReissueDue" in main)
check("proofMs latched on menubar only",
      "if (cs->proofMs == 0) cs->proofMs = now;" in main)

# Watchdog source pins.
wd = WD.read_text()
check("watchdog matches truncated greeter comm",
      "sddm-greeter*" in wd)
check("watchdog healthy needs active greeter session",
      "greeter_session_active" in wd)

_pr = re.search(r"^pkgrel=(\d+)", read("packaging/glass-shell/PKGBUILD"), re.M)
_prs = re.search(r"pkgrel = (\d+)", read("packaging/glass-shell/.SRCINFO"))
check("pkgrel >=303 (303 gen741 watchdog-regression)", bool(_pr and _prs)
      and int(_pr.group(1)) >= 303 and _pr.group(1) == _prs.group(1))

print(f"{n - len(fails)}/{n} passed")
raise SystemExit(1 if fails else 0)
