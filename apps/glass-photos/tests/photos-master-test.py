#!/usr/bin/env python3
# Security batch930: Photos must honour Settings Privacy > Photos
# master OFF. Photos has no portal table, so Settings enforces OFF
# against nothing (saved choice only); native glass-photos never
# read the switch, so opening it still recursively scanned
# Pictures+Desktop+Downloads and import still copied into Pictures.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
backend = (root / "apps/glass-photos/src/backend.cpp").read_text()
fails = []
def check(ok, label):
    print(("PASS " if ok else "FAIL ") + label)
    if not ok: fails.append(label)

check("customize/privacy-cap-allow-apps-to-request-app-photos" in backend,
      "exact Settings Photos master key read")
check("GlassWallpaper::sharedGet" in backend, "shared store read first")
check("glass-settings-team1/" in backend, "legacy Settings copy second")
check("photosMasterOn" in backend, "photosMasterOn helper exists")
check("Photos is off in Settings" in backend, "plain master-off note surfaced")

for fn, markers in [
    ("void PhotosBackend::refresh()", ["QDirIterator", "libraryRoots()"]),
    ("void PhotosBackend::setAlbum", ["m_favourites", "rebuildItems()"]),
    ("int PhotosBackend::importFiles", ["mkpath", "QFile::copy"]),
]:
    start = backend.find(fn)
    check(start >= 0, fn + " exists")
    body = backend[start:start + 2500] if start >= 0 else ""
    gate = body.find("photosMasterOn")
    for marker in markers:
        act = body.find(marker)
        check(gate >= 0 and (act < 0 or gate < act),
              fn + " gate runs before " + marker)

print(f"\n{len(fails)} FAIL" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
