#!/usr/bin/env python3
"""Regression guards for the H3/M3/M1/M2 security fixes.

H3: iso-release.yml token split -- only the publish job (which
    checks out nothing and runs no repository code) may hold
    contents:write; preflight/build stay contents:read.
M3: Settings pkexec staging TOCTOU -- no content may be staged to
    a user-writable cache path for root to install by pathname;
    root installs go through the argv-content vi() helper and
    secrets through stdin.
M1: no click-to-unlock lock fallback; locking is refused without
    PAM and only PAM success clears the lock.
M2: logind Lock/PrepareForSleep engagement + auth backoff exist.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
failures = []


def check(name, ok, detail=""):
    print(("ok  " if ok else "FAIL") + f" {name}" + (f" -- {detail}" if detail and not ok else ""))
    if not ok:
        failures.append(name)


def read(rel):
    return (ROOT / rel).read_text()


# --- H3 -----------------------------------------------------------------
iso = read(".github/workflows/iso-release.yml")
jobs = re.split(r"\n  (?=\w[\w-]*:\n)", iso.split("jobs:", 1)[1])
by_job = {}
for chunk in jobs:
    m = re.match(r"([\w-]+):", chunk.strip())
    if m:
        by_job[m.group(1)] = chunk
check("H3 jobs split", set(by_job) == {"preflight", "build", "publish"},
      str(sorted(by_job)))
for job in ("preflight", "build"):
    check(f"H3 {job} read-only",
          "contents: read" in by_job.get(job, "")
          and "contents: write" not in by_job.get(job, ""))
check("H3 publish write-only job",
      "contents: write" in by_job.get("publish", ""))
check("H3 publish checks out nothing",
      "actions/checkout" not in by_job.get("publish", ""))
check("H3 publish verifies parts sha256",
      "sha256sum" in by_job.get("publish", ""))
check("H3 existing-ISO check matches split parts",
      "startswith(want)" in iso)

# --- M3 -----------------------------------------------------------------
for rel in ("apps/glass-settings/src/settingsbackend.cpp",
            "apps/glass-settings/src/personalinputbackend.cpp"):
    src = read(rel)
    check(f"M3 {pathlib.Path(rel).name} no cache staging",
          "CacheLocation" not in src)
    check(f"M3 {pathlib.Path(rel).name} no root install-by-pathname",
          "install -D" not in src and '"-D"' not in src)
    check(f"M3 {pathlib.Path(rel).name} vi() helper present",
          "kRootInstallFn" in src and "mktemp" in src)
settings = read("apps/glass-settings/src/settingsbackend.cpp")
check("M3 no staged secret file", "stageSecretFile" not in settings
      and "vision-secret" not in settings)
check("M3 chpasswd secret on stdin", "stdinData" in settings)

# --- M1/M2 --------------------------------------------------------------
lock_qml = read("shell/qml/LockScreen.qml")
check("M1 no prototype unlock", "prototypeUnlock" not in lock_qml)
unlocks = []
for qml in (ROOT / "shell/qml").glob("*.qml"):
    if "locked = false" in qml.read_text():
        unlocks.append(qml.name)
check("M1 only LockScreen (PAM success) unlocks",
      unlocks == ["LockScreen.qml"], str(unlocks))
state = read("shell/qml/ShellState.qml")
check("M1 requestLock refuses without PAM",
      "requestLock" in state and "System.authAvailable" in state)
for rel in ("shell/qml/MenuBar.qml", "shell/qml/SearchOverlay.qml",
            "shell/qml/Wallpaper.qml"):
    check(f"M1 {pathlib.Path(rel).name} uses requestLock",
          "requestLock()" in read(rel)
          and "locked = true" not in read(rel))
system = read("shell/src/systemcontroller.cpp")
check("M2 logind Lock + PrepareForSleep watched",
      "PrepareForSleep" in system and "lockRequested" in system
      and "session/auto" in system)
check("M2 auth backoff", "m_authCooldownUntilMs" in system)
check("M2 LockedHint mirrored", "SetLockedHint" in system)

# --- C1 signing ---------------------------------------------------------
for rel in ("profile/pacman.conf", "profile/airootfs/etc/pacman.conf",
            "apps/glass-installer/src/safety.h", "README.md"):
    src = read(rel)
    visionos = src.split("[visionos]")[-1]
    check(f"C1 {rel} [visionos] never TrustAll",
          "SigLevel = Optional TrustAll" not in visionos.split("[")[0])
pkgs_yml = read(".github/workflows/packages.yml")
check("C1 sign job isolated (no checkout in sign job)",
      "VISIONOS_SIGNING_KEY" in pkgs_yml
      and pkgs_yml.split("  sign:")[1].split("  publish:")[0]
          .count("actions/checkout") == 0)
check("C1 glass-keyring shipped + trusted fingerprint",
      "glass-keyring" in pkgs_yml
      and "756C1E5EE276672E7F7893DCB25CA2FA0C531761"
          in read("packaging/glass-keyring/visionos-trusted"))

print(f"\n{len(failures)} failure(s)" if failures else "\nall guards pass")
sys.exit(1 if failures else 0)
