#!/usr/bin/env python3
"""Pre-push guard: every packaging PKGBUILD pkgver/pkgrel == .SRCINFO.

Lanes bump pkgrel in PKGBUILD and forget the .SRCINFO twin; Validate
only caught that AFTER the push (glass-notes run 267, glass-ui runs
270-272, kwin-effect-glass and glass-keyring before them), turning
main red for a one-line sync. Run this before pushing any pkgrel bump:

    python3 scripts/check-srcinfo.py            # check all 44 packages
    python3 scripts/check-srcinfo.py glass-ui   # check one package
    python3 scripts/check-srcinfo.py --fix      # sync .SRCINFO pkgver/pkgrel

--fix rewrites only the pkgver/pkgrel lines of .SRCINFO from the
PKGBUILD. Other metadata (depends/optdepends/...) still needs a real
`makepkg --printsrcinfo` regen; validate.yml checks the full set.
Committed merge-conflict markers in either file are a hard error
(batch32: markers in glass-shell/.SRCINFO passed this guard because
the first pkgrel line still matched) and --fix never rewrites a
conflicted file -- resolve the merge by hand first.
Exit 1 on any drift or missing file/field, 0 when in sync.
"""
import argparse
import glob
import os
import re
import sys


# Batch34: any run of >=7 marker chars at line start, with or
# without the usual space ("<<<<<<<HEAD", "========", ">>>>>>>>"
# from a hand-mangled merge) -- the batch33 form required exactly
# 7 plus space/EOL and let those through. No legit PKGBUILD or
# .SRCINFO line starts with 7+ of <, >, = or |.
CONFLICT_RE = re.compile(r"^(<{7,}|>{7,}|={7,}|\|{7,})", re.M)


def conflict_markers(src):
    """[(lineno, marker)] for git merge-conflict marker lines."""
    out = []
    for i, line in enumerate(src.splitlines(), 1):
        m = CONFLICT_RE.match(line)
        if m:
            out.append((i, m.group(1)))
    return out


def pkgbuild_field(src, field):
    m = re.search(rf"^{field}=([^\s#]+)", src, re.M)
    return m.group(1).strip("'\"") if m else None


def srcinfo_field(src, field):
    """(value, canonical) — canonical .SRCINFO indents fields with a tab;
    a sed pkgrel bump that eats the tab (glass-ui, Dec 20) is drift too."""
    m = re.search(rf"^([ \t]*){field} = (.+)$", src, re.M)
    if not m:
        return None, False
    return m.group(2).strip(), m.group(1) == "\t"


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--fix", action="store_true",
                    help="rewrite .SRCINFO pkgver/pkgrel from PKGBUILD")
    ap.add_argument("--root", default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), ".."),
        help="repo root (default: parent of scripts/)")
    ap.add_argument("packages", nargs="*",
                    help="package names to check (default: all)")
    args = ap.parse_args()

    dirs = sorted(glob.glob(os.path.join(args.root, "packaging", "*")))
    dirs = [d for d in dirs if os.path.isfile(os.path.join(d, "PKGBUILD"))]
    if args.packages:
        want = set(args.packages)
        dirs = [d for d in dirs if os.path.basename(d) in want]
        missing = want - {os.path.basename(d) for d in dirs}
        if missing:
            print(f"error: no packaging dir for {sorted(missing)}")
            return 1
    if not dirs:
        print("error: no packaging/*/PKGBUILD found")
        return 1

    errors, fixed = [], []
    for d in dirs:
        name = os.path.basename(d)
        pb = open(os.path.join(d, "PKGBUILD")).read()
        si_path = os.path.join(d, ".SRCINFO")
        if not os.path.isfile(si_path):
            errors.append(f"{name}: missing .SRCINFO "
                          f"(regen: cd packaging/{name} && "
                          f"makepkg --printsrcinfo > .SRCINFO)")
            continue
        si = open(si_path).read()
        conflicted = False
        for fname, text in (("PKGBUILD", pb), (".SRCINFO", si)):
            for lineno, marker in conflict_markers(text):
                errors.append(f"{name}: merge-conflict marker "
                              f"{marker!r} in {fname}:{lineno} "
                              f"(resolve by hand; --fix will not "
                              f"touch a conflicted file)")
                conflicted = True
        if conflicted:
            continue
        new_si = si
        for field in ("pkgver", "pkgrel"):
            want = pkgbuild_field(pb, field)
            have, canonical = srcinfo_field(si, field)
            if want is None or have is None:
                errors.append(f"{name}: {field} missing in "
                              f"{'PKGBUILD' if want is None else '.SRCINFO'}")
            elif want != have or not canonical:
                if args.fix:
                    new_si = re.sub(rf"^[ \t]*{field} = .+$",
                                    f"\t{field} = {want}", new_si,
                                    count=1, flags=re.M)
                    fixed.append(f"{name}: .SRCINFO {field} {have} -> {want}"
                                 + ("" if canonical else " (tab restored)"))
                else:
                    errors.append(f"{name}: {field} PKGBUILD={want} "
                                  f"!= .SRCINFO={have}"
                                  + ("" if canonical
                                     else " (missing tab indent)"))
        if new_si != si:
            with open(si_path, "w") as f:
                f.write(new_si)

    for line in fixed:
        print(f"fixed {line}")
    for line in errors:
        print(f"DRIFT {line}")
    if errors:
        if not args.fix:
            print("run: python3 scripts/check-srcinfo.py --fix")
        return 1
    print(f"srcinfo ok: {len(dirs)} packages pkgver/pkgrel in sync"
          + (f" ({len(fixed)} fixed)" if fixed else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
