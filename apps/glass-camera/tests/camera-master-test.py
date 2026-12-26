#!/usr/bin/env python3
# Security batch920: Camera must honour Settings Privacy >
# Camera master OFF. Settings enforces OFF only against the
# flatpak permission ledger; native glass-camera never read the
# switch, so opening Camera started live preview (QCamera) and
# the shutter captured via QImageCapture / direct V4L2,
# bypassing the portal entirely.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
backend = (root / "apps/glass-camera/src/backend.cpp").read_text()
fails = []
def check(ok, label):
    print(("PASS " if ok else "FAIL ") + label)
    if not ok: fails.append(label)

check("customize/privacy-cap-allow-apps-to-request-app-camera" in backend,
      "exact Settings camera master key read")
check("GlassWallpaper::sharedGet" in backend, "shared store read first")
check("glass-settings-team1/" in backend, "legacy Settings copy second")
check("cameraMasterOn" in backend, "cameraMasterOn helper exists")
check("Camera is off in Settings" in backend,
      "plain master-off note surfaced")

for fn, marker in [
    ("void CameraBackend::selectDevice", "new QCamera"),
    ("void CameraBackend::captureStill", "m_imageCapture->capture()"),
    ("void CameraBackend::captureBurst", "m_imageCapture->capture()"),
    ("void CameraBackend::startRecording", "m_recorder->record()"),
]:
    start = backend.find(fn)
    check(start >= 0, fn.split("::")[1] + " exists")
    body = backend[start:start + 4000] if start >= 0 else ""
    gate, act = body.find("cameraMasterOn"), body.find(marker)
    check(0 <= gate, fn.split("::")[1] + " checks the master switch")
    check(gate >= 0 and (act < 0 or gate < act),
          fn.split("::")[1] + " gate runs before " + marker)

print(f"\n{len(fails)} FAIL" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
