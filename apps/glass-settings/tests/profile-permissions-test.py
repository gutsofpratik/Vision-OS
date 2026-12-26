#!/usr/bin/env python3
# Security batch636: a configuration profile (.mobileconfig) can
# carry Wi-Fi passwords, VPN shared secrets and PKCS#12 private
# keys, but installProfile's root script chmodded the installed
# copy 0644 into a default-umask /etc/vision/profiles, so every
# other local account (family/Guest) could read those secrets.
# The installed file must be 0640 and its folder 0750, grouped to
# the installing user's primary group (PKEXEC_UID) so Settings can
# still list profiles and read the organisation name, while other
# accounts get nothing. Existing folders tighten on next install.
import os
import re
import stat
import subprocess
import sys
import tempfile

ROOT = os.path.join(os.path.dirname(__file__), "..", "..", "..")
SRC = os.path.join(
    ROOT, "apps/glass-settings/src/personalinputbackend.cpp")
failures = []


def check(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok:
        failures.append(name)


src = open(SRC, encoding="utf-8").read()
start = src.index("void PersonalInputBackend::installProfile")
block = src[start:src.index("\nvoid PersonalInputBackend::", start + 10)]

check("no world-readable chmod in installProfile",
      "chmod 0644" not in block)
check("file chmod 0640", "chmod 0640" in block)
check("folder chmod 0750", "chmod 0750" in block)
check("group from PKEXEC_UID", "PKEXEC_UID" in block)

# Extract the exact root sh -c script literal and run it.
m = re.search(r'QStringLiteral\(\s*("(?:[^"\\]|\\.)*"\s*)+\)\s*,\s*'
              r'QStringLiteral\("sh"\), dest\}', block)
check("root script literal found", m is not None)
if m:
    parts = re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(0))
    # Last part is the "sh" argv0 literal, not script text.
    script = "".join(parts[:-1]).encode().decode("unicode_escape")
    profile = (b'<?xml version="1.0"?><plist><dict>'
               b'<key>PayloadType</key><string>Configuration</string>'
               b'<key>Password</key><string>wifi-secret</string>'
               b'</dict></plist>')
    with tempfile.TemporaryDirectory() as td:
        dest = os.path.join(td, "vision", "profiles", "corp.mobileconfig")
        env = dict(os.environ, PKEXEC_UID=str(os.getuid()))
        for round_no in (1, 2):  # fresh install, then overwrite
            r = subprocess.run(["sh", "-c", script, "sh", dest],
                               input=profile, env=env,
                               capture_output=True)
            check(f"round {round_no} script exits 0", r.returncode == 0)
            check(f"round {round_no} content exact",
                  open(dest, "rb").read() == profile)
            fmode = stat.S_IMODE(os.stat(dest).st_mode)
            dmode = stat.S_IMODE(os.stat(os.path.dirname(dest)).st_mode)
            check(f"round {round_no} file mode 0640 (got {fmode:04o})",
                  fmode == 0o640)
            check(f"round {round_no} folder mode 0750 (got {dmode:04o})",
                  dmode == 0o750)
            check(f"round {round_no} file group is installer's",
                  os.stat(dest).st_gid == os.getgid())
        # A pre-existing world-readable folder (old installs) must
        # tighten on the next install, protecting profiles already
        # sitting in it at 0644.
        os.chmod(os.path.dirname(dest), 0o755)
        r = subprocess.run(["sh", "-c", script, "sh", dest],
                           input=profile, env=env, capture_output=True)
        check("existing folder tightens to 0750",
              r.returncode == 0
              and stat.S_IMODE(os.stat(os.path.dirname(dest)).st_mode)
              == 0o750)
        # No PKEXEC_UID: fail closed to root group, never world.
        env2 = {k: v for k, v in os.environ.items()
                if k != "PKEXEC_UID"}
        r = subprocess.run(["sh", "-c", script, "sh", dest],
                           input=profile, env=env2, capture_output=True)
        check("no PKEXEC_UID still 0640/0750",
              r.returncode == 0
              and stat.S_IMODE(os.stat(dest).st_mode) == 0o640
              and stat.S_IMODE(os.stat(os.path.dirname(dest)).st_mode)
              == 0o750)

print(f"\n{len(failures)} failure(s)" if failures else "\nall pass")
sys.exit(1 if failures else 0)
