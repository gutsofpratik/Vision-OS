#!/usr/bin/env python3
"""Gen735 gate FAIL harness: greeter watchdog + frame
delivery black persistence.

Gate facts pinned here:
- glass-greeter-watchdog killed sddm at 25s stages;
  greeter spawns 90s+, painted 90-150s once watchdog
  stopped. Proof was pgrep greeter AND kwin.
- Desktop painted once, then black through overlays/
  apps/click storm; present ageMs 435s, exposed=0,
  stalls=0, PID stable. Proof was exposed-only and
  overlay-open stood the watch down completely;
  panel watchdog gave up after one damage request.

This harness proves the fixed decision logic by
simulating the watchdog script (stubbed PATH, same
shape as greeter-watchdog-test.py) across the gate
timeline, and pins the frame-delivery code paths.
"""
import os, pathlib, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
WD = ROOT / "shell/data/systemd/glass-greeter-watchdog"
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond: fails.append(name); print("FAIL", name)
    else: print("PASS", name)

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
# SPAWN_ONLY: sddm-user proc exists, no greeter/kwin yet
if [ "${SPAWN_ONLY:-0}" = 1 ]; then
  case "$*" in *-f*) exit 1 ;; *) exit 0 ;; esac
fi
# PARTIAL: kwin only, greeter not yet (or died)
if [ "${PARTIAL:-0}" = 1 ]; then
  case "$*" in *kwin*) exit 0 ;; *greeter*) exit 1 ;; *) exit 0 ;; esac
fi
[ "${GREETER_ALIVE:-0}" = 1 ]
""",
 "loginctl": """#!/bin/sh
case "$1" in
 list-sessions) [ -n "${SESSIONS:-}" ] && echo "$SESSIONS" ;;
 show-session) printf '%s\\n' "$SESSION_PROPS" ;;
esac
exit 0
""",
 "journalctl": "#!/bin/sh\necho stub-journal\n",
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
        "PATH": f"{bindir}:/usr/bin:/bin", "CALLS": str(calls),
        "GLASS_WD_STATE": str(state),
        "GLASS_WD_CONF": str(pathlib.Path(d, "conf.d/zzzz.conf")),
        "GLASS_WD_TTY": str(pathlib.Path(d, "tty1")),
        "GLASS_WD_LOG": str(pathlib.Path(d, "wd.log")),
        "GLASS_WD_TEST_HARNESS": "1",
        "GLASS_WD_NOW": "1000", "GLASS_WD_SDDM_AGE_SEC": "60",
        "SESSIONS": "", "SESSION_PROPS": "",
    })
    env.update(env_extra)
    subprocess.run(["/bin/sh", str(WD)], env=env,
                   capture_output=True, text=True)
    return calls.read_text(), state

# Gate timeline: sddm start, systemd --user at +20s,
# kwin+greeter 90s+, painted by 150s. Watchdog ticks
# every 5s through it: ZERO restarts/stops allowed.
killed = []
for age in range(0, 175, 5):
    calls, _ = run({"SPAWN_ONLY": "1",
                    "GLASS_WD_SDDM_AGE_SEC": str(age),
                    "GLASS_WD_NOW": str(1000 + age)})
    if "restart" in calls or "stop sddm" in calls:
        killed.append(age)
check("gate timeline 0-170s spawn-proof: never killed",
      killed == [])

# Partial proof (kwin alone) is also slow-alive.
calls, _ = run({"PARTIAL": "1", "GLASS_WD_SDDM_AGE_SEC": "90"})
check("kwin-only at 90s not killed", "restart" not in calls)

# Bounded: spawn proof that never completes acts at 180s,
# stage gaps 180s, tty by ~540s -- never forever.
calls, state = run({"SPAWN_ONLY": "1",
                    "GLASS_WD_SDDM_AGE_SEC": "180"})
check("spawn-proof acts at 180s", "restart sddm" in calls)
calls, _ = run({"SPAWN_ONLY": "1", "GLASS_WD_NOW": "1100",
                "GLASS_WD_SDDM_AGE_SEC": "200"},
               {"stage": 1, "stage-at": 1000})
check("spawn-proof stage gap 180 enforced",
      "restart" not in calls)
calls, _ = run({"SPAWN_ONLY": "1", "GLASS_WD_NOW": "1200",
                "GLASS_WD_SDDM_AGE_SEC": "200"},
               {"stage": 1, "stage-at": 1000})
check("spawn-proof stage1 after 180 gap", "restart" in calls)

# Daemon-only death (HELPER_SUCCESS): fast recovery.
calls, _ = run({"GLASS_WD_SDDM_AGE_SEC": "44"})
check("daemon-only grace <45s", "restart" not in calls)
calls, _ = run({"GLASS_WD_SDDM_AGE_SEC": "45"})
check("daemon-only acts at 45s", "restart" in calls)

# No stand-down-forever: stage3 + unused tty retries;
# stage3 + tty user logged in never steals the VT.
calls, state = run({"SDDM_ACTIVE": "0", "GLASS_WD_NOW": "2000"},
                   {"stage": 3, "stage-at": 1300})
check("stage3 retries after 600s unused tty",
      "restart sddm" in calls)
calls, _ = run({"SDDM_ACTIVE": "0", "GLASS_WD_NOW": "2000",
                "SESSIONS": "3 1000 moo seat0 tty3",
                "SESSION_PROPS":
                "Type=tty\nSeat=seat0\nState=active\n"
                "Remote=no\nClass=user"},
               {"stage": 3, "stage-at": 1300})
check("stage3 never steals VT from tty user",
      "restart" not in calls and "chvt" not in calls)

# Frame delivery pins (code paths, gen735).
main = (ROOT / "shell/src/main.cpp").read_text()
panel = (ROOT / "shell/src/paneldata.h").read_text()
host = (ROOT / "shell/src/surfacehost.cpp").read_text()
hosth = (ROOT / "shell/src/surfacehost.h").read_text()
qml = (ROOT / "shell/qml/Main.qml").read_text()
check("proof on staleness alone (presentProofStale)",
      "presentProofStale" in panel and "presentProofStale" in main)
check("reconfigure only proof-unanswered + 40s stale",
      "kPresentReconfigureStaleMs = 40000" in panel
      and "presentReconfigureDue" in main)
check("reconfigure budget 60s",
      "kPresentReconfigureBudgetMs = 60000" in panel)
check("overlay-open still issues proof",
      "if (overlayOpen)" in main and "issueProof()" in main)
check("core recovery damage-only, never hide/show (gen738)",
      "damage-only recovery" in main
      and "SurfaceHost::configureWindow(cs->w)" not in main)
check("present file exposes reconfigs",
      "reconfigs=" in main)
check("requestFrame also requestUpdate",
      "w->requestUpdate()" in host)
check("reconfigureFrame invokable + visible-gated",
      "Q_INVOKABLE void reconfigureFrame" in hosth
      and "reconfigureFrame" in host
      and "!w->isVisible()" in host)
check("panel watchdog escalates, never gives up",
      "SurfaceHost.reconfigureFrame(wins[id])" in qml
      and "giving up" not in qml)
# Gen736: retries while open but backs off after 2
# unanswered reconfigures (20 s -> 5 min) so recovery
# stops feeding a hung KWin main thread.
check("panel watchdog retries while open (backoff)",
      "tries >= 2 ? 300000 : 20000" in qml
      and "Date.now() - lastTry > retryMs" in qml)
check("present-watch never exits",
      "exit(1)" not in main.split("presentWatch")[1]
      if "presentWatch" in main else False)

print(f"{n} checks, {len(fails)} failure(s)")
sys.exit(1 if fails else 0)
