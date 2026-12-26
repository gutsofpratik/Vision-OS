#!/usr/bin/env python3
# Security batch925: Screenshot must honour Settings Privacy >
# Screen & System Audio Recording master OFF. Settings enforces
# OFF only against the flatpak permission ledger (screencast
# table); native glass-screenshot never read the switch, so a
# Capture tap still spawned spectacle and read the screen
# pixels directly, bypassing the portal entirely.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
backend = (root / "apps/glass-screenshot/src/backend.cpp").read_text()
fails = []
def check(ok, label):
    print(("PASS " if ok else "FAIL ") + label)
    if not ok: fails.append(label)

check("customize/privacy-cap-allow-apps-to-request-app-"
      "screen-system-audio-recording" in backend,
      "exact Settings screen-recording master key read")
check("GlassWallpaper::sharedGet" in backend, "shared store read first")
check("glass-settings-team1/" in backend, "legacy Settings copy second")
check("screenMasterOn" in backend, "screenMasterOn helper exists")
check("Screen recording is off in Settings" in backend,
      "plain master-off note surfaced")

start = backend.find("void ShotBackend::capture")
check(start >= 0, "capture exists")
body = backend[start:start + 4000] if start >= 0 else ""
gate = body.find("screenMasterOn")
for marker in ["trustedSpectacle()", "mkpath", "m_proc.start"]:
    act = body.find(marker)
    check(gate >= 0 and (act < 0 or gate < act),
          "capture gate runs before " + marker)

print(f"\n{len(fails)} FAIL" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
