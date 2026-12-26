#!/usr/bin/env python3
# Security batch816: a downloaded .flatpakref is untrusted input.
# It names BOTH the app and the remote it installs from, and
# `flatpak install --noninteractive <ref>` adds that remote
# (future updates come from it) without ever showing the app's
# sandbox permissions. The compat verdict must therefore parse
# Name/Url out of the file, refuse refs that are missing them
# or point at a plain-http remote, and name the real app +
# remote in the verdict -- never rate an unexamined ref
# 95/Excellent "signed remote install" on the file name alone.
# Exercises scripts/compat-check.sh (the mirror table) for
# real, plus structural checks on compatroute.h/backend.cpp.
import json
import os
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[3]
failures = []


def check(ok, what):
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failures.append(what)


def ref(name=None, url=None, extra=""):
    lines = ["[Flatpak Ref]"]
    if name is not None:
        lines.append("Name=" + name)
    lines.append("Branch=stable")
    if url is not None:
        lines.append("Url=" + url)
    if extra:
        lines.append(extra)
    return "\n".join(lines) + "\n"


with tempfile.TemporaryDirectory() as td:
    td = pathlib.Path(td)
    stub = td / "bin"
    stub.mkdir()
    fake = stub / "flatpak"
    fake.write_text("#!/bin/sh\nexit 0\n")
    fake.chmod(0o755)
    env = dict(os.environ, PATH=str(stub) + os.pathsep + os.environ["PATH"])

    def verdict(filename, content):
        p = td / filename
        p.write_text(content)
        r = subprocess.run(
            ["bash", str(ROOT / "scripts/compat-check.sh"), str(p), "--json"],
            capture_output=True, text=True, env=env)
        try:
            return r.returncode, json.loads(r.stdout)
        except Exception:
            return r.returncode, {"verdict": "?", "score": -1,
                                  "reason": r.stdout + r.stderr}

    # A ref masquerading as Firefox but installing from a
    # plain-http loopback remote must be refused, not rated
    # 95/Excellent installable.
    rc, v = verdict("org.mozilla.firefox.flatpakref",
                    ref("org.mozilla.firefox", "http://127.0.0.1:8080/repo/"))
    check(rc == 2 and v["verdict"] == "blocked" and v["score"] == 5,
          "http remote ref blocked (rc=%s score=%s)" % (rc, v["score"]))

    # Missing Name or Url: nothing verifiable to install.
    rc, v = verdict("noname.flatpakref", ref(None, "https://dl.flathub.org/repo/"))
    check(rc == 2 and v["score"] == 5, "ref without Name blocked")
    rc, v = verdict("nourl.flatpakref", ref("org.example.App", None))
    check(rc == 2 and v["score"] == 5, "ref without Url blocked")

    # A Name that is not a plain app id is refused.
    rc, v = verdict("evil.flatpakref",
                    ref("../org.evil.App", "https://example.com/repo/"))
    check(rc == 2 and v["score"] == 5, "ref with path-like Name blocked")

    # Credentials embedded in the remote URL are refused.
    rc, v = verdict("creds.flatpakref",
                    ref("org.example.App", "https://user:pass@example.com/repo/"))
    check(rc == 2 and v["score"] == 5, "ref with credentialed Url blocked")

    # A genuine https ref still routes, but the verdict names
    # the real app + remote and is not rated 95/Excellent.
    rc, v = verdict("org.mozilla.firefox.flatpakref",
                    ref("org.mozilla.firefox", "https://dl.flathub.org/repo/"))
    check(rc == 0 and v["verdict"] == "installable",
          "valid https ref installable")
    check(v["score"] == 70, "valid https ref scores 70 (got %s)" % v["score"])
    check("org.mozilla.firefox" in v["reason"]
          and "dl.flathub.org" in v["reason"],
          "verdict names the real app and remote")
    check("remote" in v["reason"],
          "verdict warns the remote is added")

    # A .flatpak bundle still routes as before.
    rc, v = verdict("app.flatpak", "bundle-bytes")
    check(rc == 0 and v["score"] == 90, "flatpak bundle unchanged")

# Structural: the Store header parses the same fields and no
# longer claims permissions are shown / the install is signed.
header = (ROOT / "apps/glass-store/src/compatroute.h").read_text()
check("flatpakRefValue" in header, "compatroute parses ref fields")
check("Sandbox permissions are shown before install" not in header,
      "no false permissions-shown claim")
check("signed remote install" not in header,
      "no false signed-install claim")
check("batch816" in header, "compatroute carries the batch816 contract")
backend = (ROOT / "apps/glass-store/src/backend.cpp").read_text()
check("kFlatpakRefHeadBytes" in backend,
      "analyseFile reads a bounded full ref, not just 1024 bytes")

print("flatpakref: %s" % ("ALL PASS" if not failures
                          else "%d FAIL" % len(failures)))
sys.exit(1 if failures else 0)
