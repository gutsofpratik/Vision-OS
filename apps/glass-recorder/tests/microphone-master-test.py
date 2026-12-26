#!/usr/bin/env python3
"""Security batch915: Settings Privacy > Microphone master OFF
must stop native Voice Memos recording too.

The master switch (customize/privacy-cap-allow-apps-to-request-
app-microphone in the shared store) was enforced only against the
flatpak permission ledger in Settings. Native Voice Memos never
read it: startRecording() spawned pw-record/arecord directly,
bypassing the portal, so turning Microphone off still captured
the microphone on a Record tap.
"""
import pathlib
import sys

root = pathlib.Path(__file__).resolve().parents[3]
backend = (root / "apps/glass-recorder/src/backend.cpp").read_text()
failures = []
checks = 0


def check(ok, what):
    global checks
    checks += 1
    if not ok:
        failures.append(what)
        print("FAIL:", what)


KEY = "customize/privacy-cap-allow-apps-to-request-app-microphone"
check(KEY in backend, "backend reads the exact Settings master key")
check('#include "glasswallpaper.h"' in backend,
      "backend reads the shared store Settings writes")
check("batch915" in backend, "batch915 comment present")
check("Microphone is off in Settings" in backend,
      "plain master-off error surfaced")

start = backend.find("void RecorderBackend::startRecording()")
check(start >= 0, "startRecording exists")
body = backend[start:start + 3000] if start >= 0 else ""
gate = body.find("microphoneMasterOn")
tool = body.find("trustedRecorderTool()")
spawn = body.find("m_proc->start")
check(gate >= 0, "startRecording checks the master switch")
check(0 <= gate < tool, "master gate runs before tool lookup")
check(spawn < 0 or gate < spawn, "master gate runs before spawn")
check("mkpath" not in body[:gate] if gate >= 0 else False,
      "refusal creates no folder/file")

print(f"\n{checks - len(failures)}/{checks} PASS"
      if not failures else f"\n{len(failures)} FAIL / {checks}")
sys.exit(1 if failures else 0)
