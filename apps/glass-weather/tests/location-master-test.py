#!/usr/bin/env python3
"""Security batch910: Settings Privacy > Location Services master
OFF must stop native Weather locating too.

The master switch (customize/privacy-cap-allow-apps-to-request-
app-location-services in the shared store) was enforced only
against the flatpak permission ledger in Settings. Native Weather
never read it: useCurrentLocation() went straight to GeoClue2
(allowed=true in the shipped geoclue conf) and, on any failure,
to the ipwho.is/ipapi.co IP-location fallback -- so turning
Location Services off still located the user, and disclosed the
connection to two third-party services, on a Current Location tap.
"""
import pathlib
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
location_h = (weather / "src/location.h").read_text()
location_cpp = (weather / "src/location.cpp").read_text()

KEY = "customize/privacy-cap-allow-apps-to-request-app-location-services"
check(KEY in backend, "backend reads the exact Settings master key")
check('#include "glasswallpaper.h"' in backend,
      "backend reads the shared store Settings writes")
check("locationMasterOffNote" in location_h
      and "locationMasterOffNote" in location_cpp,
      "plain master-off note exists in location policy")
check("locationMasterOffNote" in backend,
      "backend surfaces the master-off note")

# The gate must run before any GeoClue D-Bus or IP-fallback work
# inside useCurrentLocation().
start = backend.find("void WeatherBackend::useCurrentLocation()")
check(start >= 0, "useCurrentLocation exists")
body = backend[start:start + 4000] if start >= 0 else ""
gate = body.find("locationServicesMasterOn")
bus = body.find("QDBusConnection::systemBus()")
ip = body.find("startIpFallback")
check(gate >= 0, "useCurrentLocation checks the master switch")
check(0 <= gate < bus, "master gate runs before GeoClue D-Bus")
check(ip < 0 or gate < ip, "master gate runs before IP fallback")
check("m_locating = true" not in body[:gate] if gate >= 0 else False,
      "refusal never enters the locating state")

print(f"\n{checks - len(failures)}/{checks} PASS"
      if not failures else f"\n{len(failures)} FAIL / {checks}")
sys.exit(1 if failures else 0)
