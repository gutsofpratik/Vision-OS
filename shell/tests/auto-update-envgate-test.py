#!/usr/bin/env python3
"""glass-auto-update env-override gate (security batch506).

The script runs as root from systemd units (install/download/
clean-stale-lock, no User=). Its GLASS_PACMAN / GLASS_REFLECTOR /
GLASS_SNAPPER / GLASS_MIRRORLIST / GLASS_DB_LOCK / status / lock
env overrides were honoured unconditionally: a leaked/manager
environment could point root at a user-writable "pacman", make
root rm an arbitrary db-lock path, or mv a healed mirrorlist
over an arbitrary file. Overrides are now test fixtures only:
GLASS_AUTO_UPDATE_TEST_HARNESS=1 AND canonical temp path
(/tmp, /var/tmp, /dev/shm; symlinks resolved). Numeric hooks
are bounded (TIMEOUT=0 is "no timeout" to GNU timeout).

Run as a non-root user (the ungated case then cannot touch the
real /etc mirrorlist or /var status dir; victims below are the
assertions either way).
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.join(os.path.dirname(__file__), "..", "..")
SCRIPT = os.path.join(ROOT, "shell/data/systemd/glass-auto-update")
failures = []


def check(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond:
        failures.append(name)


def make_env(tmp, harness=None, pacman_body="echo fake-pacman-ran; exit 0\n"):
    fake = os.path.join(tmp, "pacman")
    with open(fake, "w") as f:
        f.write("#!/bin/bash\n" + pacman_body)
    os.chmod(fake, 0o755)
    env = dict(os.environ)
    for k in list(env):
        if k.startswith("GLASS_"):
            del env[k]
    env.update({
        "GLASS_DB_LOCK": os.path.join(tmp, "db.lck"),
        "GLASS_AUTO_UPDATE_STATUS_DIR": os.path.join(tmp, "status"),
        "GLASS_AUTO_UPDATE_LOCK": os.path.join(tmp, "own.lock"),
        "GLASS_PACMAN": fake,
        "GLASS_SNAPPER": os.path.join(tmp, "no-snapper"),
        "GLASS_AUTO_UPDATE_TIMEOUT": "3",
        "GLASS_AUTO_UPDATE_RETRY_SECS": "1",
        "GLASS_AUTO_UPDATE_MAX_WAIT": "2",
        "GLASS_MIRRORLIST": os.path.join(tmp, "mirrorlist"),
        "GLASS_REFLECTOR": os.path.join(tmp, "no-reflector"),
    })
    if harness is not None:
        env["GLASS_AUTO_UPDATE_TEST_HARNESS"] = harness
    return env


def read_or(path, fallback="<missing>"):
    try:
        with open(path) as f:
            return f.read()
    except OSError:
        return fallback


def run(env, mode="install"):
    return subprocess.run(["bash", SCRIPT, mode], env=env,
                          capture_output=True, text=True, timeout=30)


# 1. No harness: leaked env must not arm root paths/binaries.
with tempfile.TemporaryDirectory() as tmp:
    env = make_env(tmp)
    with open(env["GLASS_DB_LOCK"], "w") as f:
        f.write("victim-lock")
    with open(env["GLASS_MIRRORLIST"], "w") as f:
        f.write("victim-mirrorlist\n")
    r = run(env)
    check("batch506 no-harness fake pacman not run",
          "fake-pacman-ran" not in r.stdout)
    check("batch506 no-harness db-lock victim untouched",
          read_or(env["GLASS_DB_LOCK"]) == "victim-lock")
    check("batch506 no-harness mirrorlist victim byte-exact",
          read_or(env["GLASS_MIRRORLIST"]) == "victim-mirrorlist\n")

# 2. Harness=1 but overrides outside temp: still ignored.
with tempfile.TemporaryDirectory(dir=os.path.expanduser("~")) as tmp:
    env = make_env(tmp, harness="1")
    with open(env["GLASS_DB_LOCK"], "w") as f:
        f.write("victim-lock")
    with open(env["GLASS_MIRRORLIST"], "w") as f:
        f.write("victim-mirrorlist\n")
    r = run(env)
    check("batch506 harness non-temp fake pacman not run",
          "fake-pacman-ran" not in r.stdout)
    check("batch506 harness non-temp victims untouched",
          read_or(env["GLASS_DB_LOCK"]) == "victim-lock"
          and read_or(env["GLASS_MIRRORLIST"])
          == "victim-mirrorlist\n")

# 3. Harness=1 + temp symlink escaping to a home victim: the
#    mirrorlist override is rejected, victim byte-exact, while
#    the genuine temp fake pacman still runs.
with tempfile.TemporaryDirectory() as tmp, \
        tempfile.TemporaryDirectory(dir=os.path.expanduser("~")) as home:
    env = make_env(tmp, harness="1")
    victim = os.path.join(home, "victim-mirrorlist")
    with open(victim, "w") as f:
        f.write("victim-mirrorlist\n")
    os.symlink(victim, env["GLASS_MIRRORLIST"])
    r = run(env)
    check("batch506 symlink-escape mirrorlist victim byte-exact",
          read_or(victim) == "victim-mirrorlist\n")
    check("batch506 symlink-escape temp fake still runs",
          "fake-pacman-ran" in r.stdout and r.returncode == 0)

# 4. Harness=1 + temp overrides: fixture behaviour preserved,
#    and a bogus TIMEOUT (0/abc = unbounded to GNU timeout)
#    falls back instead of breaking/unbounding the run.
with tempfile.TemporaryDirectory() as tmp:
    env = make_env(tmp, harness="1")
    env["GLASS_AUTO_UPDATE_TIMEOUT"] = "abc"
    with open(env["GLASS_MIRRORLIST"], "w") as f:
        f.write("Server = https://example.invalid/$repo/os/$arch\n")
    r = run(env)
    check("batch506 harness temp fake runs, TIMEOUT bogus bounded",
          "fake-pacman-ran" in r.stdout and r.returncode == 0)

print(f"\n{len(failures)} failure(s)" if failures else "\nall pass")
sys.exit(1 if failures else 0)
