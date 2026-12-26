#!/usr/bin/env python3
"""Frontend batch777: Testing batch774 FormatChip F1-F8.

The no-preview stage carried inert pill-shaped chips whose green
"good" was a label match (MJPG/YUYV), false for Qt-only cameras
(resolution labels), false for non-capture devices, and silent
about which format capture actually uses. Format capability now
has one labelled home (Devices detail in the panel); the stage
shows only the actionable reason preview is unavailable.
Static source checks; harness is NOT VM proof.
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
qml = (ROOT / "apps/glass-camera/qml/Main.qml").read_text()
cpp = (ROOT / "apps/glass-camera/src/backend.cpp").read_text()
fails = []


def check(name, ok):
    print(("ok  " if ok else "FAIL") + " " + name)
    if not ok:
        fails.append(name)


# F2/F5: no fake control, no duplicated capability row on stage.
check("FormatChip component gone", "component FormatChip" not in qml)
check("no label-match good colour",
      'modelData === "MJPG"' not in qml and "good:" not in qml)
check("stage has no formats Flow",
      "win.device.formats" not in qml.split("GlassButton")[0]
      or "Repeater { model: win.device ? win.device.formats" not in qml)

# F1: truth derived from capability + chosen format, not label text.
check("backend dedupes + drops empty fourcc",
      "formats.contains(f)" in cpp and "!f.isEmpty()" in cpp)
check("backend reports captureFormat (MJPG preferred)",
      '"captureFormat"' in cpp and "used for capture" in qml)
check("Qt-only list labelled resolutions",
      '"formatsAreResolutions"' in cpp
      and "Resolutions:" in qml and "Formats:" in qml)
check("non-capture never marked usable",
      "captureFormat" in cpp.split("probeDevice")[1].split("yuyvToImage")[0]
      and "cannot capture" in qml)

# F3/F8: one AT announcement carrying device + formats + chosen.
check("detail AT name carries device and formats",
      "Accessible.role: Accessible.StaticText" in qml
      and qml.count("formatSummary(") >= 3)
check("detail text is PlainText (device-chosen strings)",
      qml.count("textFormat: Text.PlainText") >= 1
      and "devDetail" in qml)

# F4: capped list with +N, empty-state line.
check("visible formats capped with +N more",
      "more" in qml and "slice(0, 12)" in qml)
check("empty formats stated, not blank",
      "No formats reported" in qml
      and "No resolutions reported" in qml)

# F6: geometry guards + RTL mirroring on the detail text.
check("stage column width never negative",
      "Math.max(0, Math.min(460, stage.width - 80))" in qml)
check("detail mirrors in RTL",
      "LayoutMirroring.enabled" in qml)

# F7: no hardcoded chip fills; IC raises stage subtitle alpha.
check("no hardcoded chip rgba fills",
      "Qt.rgba(0.2, 0.75, 0.4" not in qml)
check("increaseContrast honoured on stage copy",
      "Theme.increaseContrast ? 0.92 : 0.68" in qml)

print(f"\n{len(fails)} failure(s)" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
