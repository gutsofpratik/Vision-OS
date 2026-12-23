#!/usr/bin/env python3
"""Guards for the Weather current-location fix (Dec 23, 2026).

Pratik: current location not fetching, showing error; sidebar
icon everything. Root causes guarded here so they cannot return:
GeoClue-only with a 30 s wait and raw technical error text, the
Current Location sidebar row vanishing once any place existed,
and the globe glyph standing in for the mac location arrow.
"""
import json
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parents[3]
weather = root / "apps/glass-weather"
failures = []
checks = 0


def check(ok, what):
    global checks
    checks += 1
    if not ok:
        failures.append(what)
        print("FAIL:", what)


backend = (weather / "src/backend.cpp").read_text()
backend_h = (weather / "src/backend.h").read_text()
qml = (weather / "qml/Main.qml").read_text()
cmake = (weather / "CMakeLists.txt").read_text()

# No raw technical error text in user-facing strings. Comments and
# D-Bus interface names are internal; quoted prose is not.
for name, text in [("backend.cpp", backend), ("Main.qml", qml)]:
    literals = [m.group(1) for m in
                re.finditer(r'"([^"\\]*(?:\\.[^"\\]*)*)"', text)
                if "org.freedesktop" not in m.group(1)
                and not m.group(1).startswith("/org/")
                and not m.group(1).startswith("org.glassos")]
    for jargon in ["GeoClue2", "D-Bus", "never guesses",
                   "replied with HTTP", "replied HTTP",
                   "network error", "manualFallback"]:
        bad = [lit for lit in literals if jargon in lit]
        check(not bad,
              f"{name}: {len(literals)} user strings free of "
              f"{jargon!r}" + (f": {bad[0][:60]!r}" if bad else ""))

# Fallback chain exists and is wired in order.
check("startIpFallback" in backend, "approximate fallback exists")
check("https://ipwho.is/" in backend, "ipwho.is fallback service")
check("https://ipapi.co/json/" in backend, "ipapi.co second service")
check("parseIpWho" in backend and "parseIpApi" in backend,
      "both IP shapes parsed strictly")
check("geoClueFailed" in backend, "system failure falls through")
check("setInterval(9000)" in backend, "system wait is 9 s, not 30")
check("setInterval(30000)" not in backend, "30 s hang is gone")
check("currentLocationIndex" in backend, "cached place lookup exists")
check("m_selected = cached" in backend,
      "cached place selected instantly on tap")
check("locationSource" in backend, "fix source persisted")
check("approximateNote" in backend, "approximate fix disclosed")
check("permissionNote" in backend, "permission refusal disclosed plainly")
check("src/location.cpp" in cmake or "location.cpp" in cmake,
      "location module in build")
check('#include "location.h"' in backend_h, "backend uses location policy")

# Sidebar: row always present, location arrow, refresh affordance.
check("visible: Weather.places.length === 0" not in qml,
      "Current Location row no longer vanishes with places")
check('name: "location"' in qml, "sidebar uses location arrow glyph")
check('name: "globe"' not in qml, "globe glyph gone from Weather")
check("currentSubtitle" in qml, "sidebar row subtitle states source")
check("Approximate · tap to update" in qml,
      "approximate state named in sidebar")
check("Last known · tap to update" in qml,
      "last-known state named in sidebar")
check("isCurrentLocation === true" in qml,
      "place card carries location arrow")
check("Approximate location · from your internet connection" in qml,
      "hero discloses approximate source")
check("tap the location button" not in qml,
      "hero no longer references a nonexistent button")

# Shared icon: file, manifest, IconMap all agree.
icon = root / "assets/system-icons/mactahoe/location.svg"
check(icon.exists(), "location.svg vendored")
if icon.exists():
    svg = icon.read_text()
    check('fill="#ffffff"' in svg, "location glyph placeholder-white fill")
    check("viewBox=\"0 0 16 16\"" in svg, "location glyph 16 grid")
manifest = json.loads(
    (root / "assets/system-icons/manifest.json").read_text())
entry = manifest.get("icons", manifest).get("location") \
    if isinstance(manifest, dict) else None
if entry is None and isinstance(manifest, dict):
    # manifest may nest entries under a top-level key
    for v in manifest.values():
        if isinstance(v, dict) and "location" in v:
            entry = v["location"]
            break
check(entry is not None, "location in icon manifest")
if entry:
    check(entry.get("svg") == "mactahoe/location.svg",
          "manifest points at location.svg")
iconmap = (root / "apps/glass-ui/qml/IconMap.js").read_text()
check('"location": "mark-location-symbolic"' in iconmap,
      "IconMap knows location")
check('"sidebar": "sidebar-show-symbolic"' in iconmap,
      "sidebar toggle glyph still mapped")
check((root / "assets/system-icons/mactahoe/sidebar.svg").exists(),
      "sidebar glyph file present")

# Packaging: geoclue is a real dependency, not an optdepend the
# installed system may lack.
pkgbuild = (root / "packaging/glass-weather/PKGBUILD").read_text()
check("optdepends=('geoclue" not in pkgbuild,
      "geoclue no longer optdepends-only")
check(re.search(r"^depends=\(.*'geoclue'", pkgbuild, re.M) is not None,
      "geoclue in depends")

print(f"{checks} checks, {len(failures)} failures")
sys.exit(1 if failures else 0)
