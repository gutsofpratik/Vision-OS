#!/usr/bin/env python3
"""Gen744 watchdog CPU: resident daemon, no per-tick respawn.

Gate FAIL (vm-gate11): login first try, greeter missing=0,
but watchdog ticks still consumed 1.04-1.18 CPU-s each at
15s cadence. Tick body was already builtins-only/early-exit;
the burn is the per-tick /bin/sh exec + libc + parse under
TCG. Fix: service runs the script resident (--daemon),
wd_tick looped every 15s, FIFO read -t as zero-spawn sleep.

This harness runs the real daemon (bash) against a fake
healthy greeter (real truncated comm sddm-greeter-qt) and
proves: first tick lands (healthy-since written), daemon
stays resident, spawns no children, and its own CPU over
the window is near zero. Single-shot behaviour is covered
by greeter-watchdog-test.py / watchdog-regression-gen741.
"""
import os, pathlib, subprocess, tempfile, time

ROOT = pathlib.Path(__file__).resolve().parents[2]
WD = ROOT / "shell/data/systemd/glass-greeter-watchdog"
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)

svc = (ROOT / "shell/data/systemd/glass-greeter-watchdog.service").read_text()
check("service resident", "Type=simple" in svc and "--daemon" in svc)
check("service restart", "Restart=always" in svc)
check("timer retired", not (
    ROOT / "shell/data/systemd/glass-greeter-watchdog.timer").exists())
preset = (ROOT / "shell/data/systemd/90-vision.preset").read_text()
check("preset enables service",
      "enable glass-greeter-watchdog.service" in preset
      and "glass-greeter-watchdog.timer" not in preset)
install = (ROOT / "packaging/glass-shell/glass-shell.install").read_text()
check("scriptlet retires timer, arms service",
      "disable --now glass-greeter-watchdog.timer" in install
      and "enable glass-greeter-watchdog.service" in install)

with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d)
    proc = d / "proc"; proc.mkdir()
    now = int(time.time())
    (proc / "uptime").write_text("10000.00 1.00\n")
    (proc / "stat").write_text(f"btime {now - 10000}\n")
    for pid, comm, uid in [(100, "sddm", 0),
                           (200, "sddm-greeter-qt", 961),
                           (300, "kwin_wayland", 961)]:
        pd = proc / str(pid); pd.mkdir()
        (pd / "comm").write_text(comm + "\n")
        (pd / "status").write_text(f"Name:\t{comm}\nUid:\t{uid}\t{uid}\t{uid}\t{uid}\n")
        (pd / "stat").write_text(
            f"{pid} ({comm}) " + " ".join(["S"] + ["0"] * 18 + ["990000"]) + "\n")
    sessions = d / "sessions"; sessions.mkdir()
    (sessions / "c1").write_text(
        "TYPE=wayland\nCLASS=greeter\nSTATE=active\nSEAT=seat0\nREMOTE=0\n")
    passwd = d / "passwd"
    passwd.write_text("root:x:0:0::/root:/bin/bash\nsddm:x:961:961::/var/lib/sddm:/usr/bin/nologin\n")
    state = d / "state"
    env = dict(os.environ,
               GLASS_WD_TEST_HARNESS="1",
               GLASS_WD_STATE=str(state),
               GLASS_WD_PROC_DIR=str(proc),
               GLASS_WD_SESSIONS_DIR=str(sessions),
               GLASS_WD_PASSWD=str(passwd),
               GLASS_WD_CONF=str(d / "conf"),
               GLASS_WD_TTY=str(d / "tty"),
               GLASS_WD_LOG=str(d / "wd.log"))
    p = subprocess.Popen(["bash", str(WD), "--daemon"], env=env,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        # First tick is at +10s (retired timer OnBootSec).
        deadline = time.time() + 16
        while time.time() < deadline and not (state / "healthy-since").exists():
            time.sleep(0.25)
        check("daemon first tick healthy latch",
              (state / "healthy-since").exists())
        check("daemon resident after tick", p.poll() is None)
        children = subprocess.run(
            ["pgrep", "-P", str(p.pid)], capture_output=True, text=True).stdout.strip()
        check("daemon spawns no children", children == "")
        stat = pathlib.Path(f"/proc/{p.pid}/stat").read_text().rsplit(") ", 1)[1].split()
        cpu_ticks = int(stat[11]) + int(stat[12])  # utime+stime, USER_HZ=100
        check(f"daemon CPU near zero ({cpu_ticks} ticks)", cpu_ticks <= 20)
        check("no stage action on healthy greeter",
              not (state / "stage").exists())
    finally:
        p.terminate()
        p.wait(timeout=5)

print(f"{n - len(fails)}/{n} passed")
raise SystemExit(1 if fails else 0)
