#!/usr/bin/env python3
"""glass-auto-update lock behaviour (Pratik VM Dec 21 23:10 IST).

Fake pacman + temp db.lck prove: stale lock cleaned, live
lock untouched + yield, manual pacman yield, killed/timed-out
run leaves no stale lock, status file written.
"""
import os
import stat
import subprocess
import sys
import fcntl
import tempfile
import threading
import time

ROOT = os.path.join(os.path.dirname(__file__), "..", "..")
SCRIPT = os.path.join(ROOT, "shell/data/systemd/glass-auto-update")
failures = []


def check(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond:
        failures.append(name)


def make_env(tmp, pacman_body):
    fake = os.path.join(tmp, "pacman")
    with open(fake, "w") as f:
        f.write("#!/bin/bash\n" + pacman_body)
    os.chmod(fake, 0o755)
    env = dict(os.environ)
    env.update({
        "GLASS_DB_LOCK": os.path.join(tmp, "db.lck"),
        "GLASS_AUTO_UPDATE_STATUS_DIR": os.path.join(tmp, "status"),
        "GLASS_AUTO_UPDATE_LOCK": os.path.join(tmp, "own.lock"),
        "GLASS_PACMAN": fake,
        "GLASS_SNAPPER": os.path.join(tmp, "no-snapper"),
        "GLASS_AUTO_UPDATE_TIMEOUT": "3",
        "GLASS_AUTO_UPDATE_RETRY_SECS": "1",
        "GLASS_AUTO_UPDATE_MAX_WAIT": "2",
    })
    return env


def run(env, mode="install"):
    return subprocess.run(["bash", SCRIPT, mode], env=env,
                          capture_output=True, text=True, timeout=30)


# 1. Stale lock, no holder: cleaned, update runs, success.
with tempfile.TemporaryDirectory() as tmp:
    env = make_env(tmp, "echo fake-pacman-ran; exit 0\n")
    open(env["GLASS_DB_LOCK"], "w").close()
    r = run(env)
    check("stale lock cleaned + update runs",
          r.returncode == 0 and "fake-pacman-ran" in r.stdout
          and not os.path.exists(env["GLASS_DB_LOCK"]))
    status = open(os.path.join(tmp, "status/auto-update-status")).read()
    check("status success written", "state=success" in status)

# 2. clean-stale-lock mode removes stale, writes idle.
with tempfile.TemporaryDirectory() as tmp:
    env = make_env(tmp, "exit 0\n")
    open(env["GLASS_DB_LOCK"], "w").close()
    r = run(env, "clean-stale-lock")
    check("boot cleanup removes stale lock",
          r.returncode == 0
          and not os.path.exists(env["GLASS_DB_LOCK"]))

# 3. Live holder: a process named pacman holding db.lck open
#    must keep its lock; auto-update yields, never removes.
with tempfile.TemporaryDirectory() as tmp:
    env = make_env(tmp, "exit 0\n")
    open(env["GLASS_DB_LOCK"], "w").close()
    holder = subprocess.Popen(
        ["bash", "-c",
         'exec -a pacman sleep 10 < "$1"', "x", env["GLASS_DB_LOCK"]])
    try:
        time.sleep(0.5)
        r = run(env)
        check("live lock untouched + yield",
              r.returncode == 0
              and os.path.exists(env["GLASS_DB_LOCK"])
              and "yields" in r.stdout)
        r2 = run(env, "clean-stale-lock")
        check("boot cleanup leaves live lock",
              os.path.exists(env["GLASS_DB_LOCK"]))
    finally:
        holder.kill()
        holder.wait()

# 4. Pacman failure leaving db.lck: cleaned afterwards.
with tempfile.TemporaryDirectory() as tmp:
    env = make_env(tmp, 'touch "$GLASS_DB_LOCK"; exit 1\n')
    r = run(env)
    check("failed run leaves no stale lock",
          r.returncode == 1
          and not os.path.exists(env["GLASS_DB_LOCK"]))
    status = open(os.path.join(tmp, "status/auto-update-status")).read()
    check("status failed written", "state=failed" in status)

# 5. Hung pacman: hard timeout kills it, lock cleaned.
with tempfile.TemporaryDirectory() as tmp:
    env = make_env(tmp, 'touch "$GLASS_DB_LOCK"; sleep 30\n')
    start = time.time()
    r = run(env)
    elapsed = time.time() - start
    check("hung run timed out + lock cleaned",
          r.returncode in (124, 137) and elapsed < 15
          and not os.path.exists(env["GLASS_DB_LOCK"]))

# 6. Own-lock contention (download vs install timers share
#    OnBootSec=20min): the loser must WAIT and then run, not
#    exit 0 and skip its mode for 24h (OnUnitInactiveSec).
with tempfile.TemporaryDirectory() as tmp:
    env = make_env(tmp, "echo fake-pacman-ran; exit 0\n")
    env["GLASS_AUTO_UPDATE_MAX_WAIT"] = "10"
    lockf = open(env["GLASS_AUTO_UPDATE_LOCK"], "w")
    fcntl.flock(lockf, fcntl.LOCK_EX)
    threading.Timer(2.5, lambda: (fcntl.flock(lockf, fcntl.LOCK_UN),
                                   lockf.close())).start()
    start = time.time()
    r = run(env)
    check("own-lock loser waits then runs",
          r.returncode == 0 and "fake-pacman-ran" in r.stdout
          and "waits" in r.stdout and time.time() - start >= 2)
    spath = os.path.join(tmp, "status/auto-update-status")
    status = open(spath).read() if os.path.exists(spath) else ""
    check("waited run status success", "state=success" in status)

# 7. Manual pacman yield is also a wait, not a 24h skip:
#    when the manual run ends, the automatic install runs.
with tempfile.TemporaryDirectory() as tmp:
    env = make_env(tmp, "echo fake-pacman-ran; exit 0\n")
    env["GLASS_AUTO_UPDATE_MAX_WAIT"] = "10"
    open(env["GLASS_DB_LOCK"], "w").close()
    holder = subprocess.Popen(
        ["bash", "-c",
         'exec -a pacman sleep 10 < "$1"', "x", env["GLASS_DB_LOCK"]])
    threading.Timer(2.5, holder.kill).start()
    try:
        r = run(env)
        check("manual yield waits then runs",
              r.returncode == 0 and "fake-pacman-ran" in r.stdout
              and "waits" in r.stdout)
    finally:
        holder.kill()
        holder.wait()

# 8. Units: script-backed, no boot-time Persistent catch-up.
units = os.path.join(ROOT, "shell/data/systemd")
svc = open(os.path.join(units, "glass-update-install.service")).read()
timer = open(os.path.join(units, "glass-update-install.timer")).read()
check("install service script-backed",
      "ExecStart=/usr/lib/glassos/glass-auto-update install" in svc
      and "pacman -Syu" not in svc)
dl = open(os.path.join(units, "glass-update-download.service")).read()
check("unit timeout covers wait+snapshot+pacman budget",
      "TimeoutStartSec=11400" in svc
      and "TimeoutStartSec=11400" in dl)
check("timer not boot catch-up",
      "OnBootSec=20min" in timer and "Persistent=true" not in timer)
rm = open(os.path.join(units, "glass-remove-installer.service")).read()
check("installer removal live-guarded",
      "ConditionPathExists=!/run/archiso/bootmnt" in rm
      and "pacman -Rns --noconfirm glass-installer" in rm)

print(f"\n{len(failures)} failure(s)" if failures else "\nall pass")
sys.exit(1 if failures else 0)
