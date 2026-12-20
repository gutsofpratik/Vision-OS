#!/usr/bin/env python3
"""Regression test for scripts/check-srcinfo.py (batch33).

Batch32 committed merge-conflict markers in glass-shell/.SRCINFO
(pkgrel 134 vs 132) and the guard passed over them because the
first pkgrel line still matched the PKGBUILD. Markers in either
file must fail, and --fix must never rewrite a conflicted file.
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
GUARD = os.path.join(HERE, "check-srcinfo.py")

PB = "pkgname=demo\npkgver=0.1.0\npkgrel=5\n"
SI = "pkgbase = demo\n\tpkgver = 0.1.0\n\tpkgrel = 5\n\npkgname = demo\n"
CONFLICT_SI = ("pkgbase = demo\n\tpkgver = 0.1.0\n"
               "<<<<<<< HEAD\n\tpkgrel = 5\n=======\n"
               "\tpkgrel = 3\n>>>>>>> other\n\npkgname = demo\n")
CONFLICT_PB = "pkgname=demo\npkgver=0.1.0\n<<<<<<< HEAD\npkgrel=5\n=======\npkgrel=3\n>>>>>>> other\n"
DRIFT_SI = SI.replace("pkgrel = 5", "pkgrel = 3")

failures = []


def check(label, cond):
    print(("ok  " if cond else "FAIL") + " " + label)
    if not cond:
        failures.append(label)


def run(root, *args):
    return subprocess.run([sys.executable, GUARD, "--root", root, *args],
                          capture_output=True, text=True)


def fixture(pb, si):
    root = tempfile.mkdtemp(prefix="srcinfo-test-")
    d = os.path.join(root, "packaging", "demo")
    os.makedirs(d)
    with open(os.path.join(d, "PKGBUILD"), "w") as f:
        f.write(pb)
    with open(os.path.join(d, ".SRCINFO"), "w") as f:
        f.write(si)
    return root, os.path.join(d, ".SRCINFO")


root, _ = fixture(PB, SI)
check("clean pair passes", run(root).returncode == 0)

root, si_path = fixture(PB, CONFLICT_SI)
r = run(root)
check("conflict markers in .SRCINFO fail", r.returncode == 1
      and "merge-conflict marker" in r.stdout)
r = run(root, "--fix")
check("--fix refuses conflicted .SRCINFO", r.returncode == 1
      and open(si_path).read() == CONFLICT_SI)

root, si_path = fixture(CONFLICT_PB, SI)
r = run(root)
check("conflict markers in PKGBUILD fail", r.returncode == 1
      and "merge-conflict marker" in r.stdout)
r = run(root, "--fix")
check("--fix refuses conflicted PKGBUILD", r.returncode == 1
      and open(si_path).read() == SI)

# Batch34: hand-mangled markers (no space, 8 chars) must fail too.
for label, bad in (
        ("no-space marker in .SRCINFO fails",
         SI.replace("\tpkgrel = 5", "<<<<<<<HEAD\n\tpkgrel = 5")),
        ("8-char marker in .SRCINFO fails",
         SI.replace("\tpkgrel = 5", "========\n\tpkgrel = 5")),
        ("8-char close marker in PKGBUILD fails",
         PB + ">>>>>>>> other\n")):
    if "PKGBUILD" in label:
        root, _ = fixture(bad, SI)
    else:
        root, _ = fixture(PB, bad)
    r = run(root)
    check(label, r.returncode == 1
          and "merge-conflict marker" in r.stdout)

root, si_path = fixture(PB, DRIFT_SI)
check("plain drift still fails check", run(root).returncode == 1)
r = run(root, "--fix")
check("--fix still syncs plain drift", r.returncode == 0
      and "\tpkgrel = 5\n" in open(si_path).read())

print(f"{'FAIL' if failures else 'PASS'}: check-srcinfo-test "
      f"({len(failures)} failures)")
sys.exit(1 if failures else 0)
