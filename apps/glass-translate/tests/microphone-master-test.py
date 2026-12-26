#!/usr/bin/env python3
"""Security batch1020: Settings Privacy > Microphone master OFF
must stop Translate dictation too.

The master switch (customize/privacy-cap-allow-apps-to-request-
app-microphone) is enforced by Settings only against the flatpak
permission ledger. Native Translate never read it: startDictation()
spawned pw-record directly, bypassing the portal, so with
Microphone off a mic tap still captured the microphone (batch915
gated Voice Memos only; this is the Translate dictation surface).
"""
import pathlib
import sys

root = pathlib.Path(__file__).resolve().parents[3]
backend = (root / "apps/glass-translate/src/backend.cpp").read_text()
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
check("batch1020" in backend, "batch1020 comment present")
check("Microphone is off in Settings" in backend,
      "plain master-off error surfaced")

start = backend.find("bool TranslateBackend::startDictation")
check(start >= 0, "startDictation exists")
body = backend[start:start + 4000] if start >= 0 else ""
gate = body.find("microphoneMasterOn")
tool = body.find("trustedTranslateTool")
spawn = body.find("new QProcess")
check(gate >= 0, "startDictation checks the master switch")
check(0 <= gate < tool, "master gate runs before tool lookup")
check(spawn < 0 or gate < spawn, "master gate runs before spawn")
check("QFile::remove" not in body[:gate] if gate >= 0 else False,
      "refusal touches no wav file")

avail = backend.find("bool TranslateBackend::dictationAvailable")
abody = backend[avail:avail + 600] if avail >= 0 else ""
check("microphoneMasterOn" in abody,
      "dictationAvailable is false while master OFF")

print(f"\n{checks - len(failures)}/{checks} PASS"
      if not failures else f"\n{len(failures)} FAIL / {checks}")
sys.exit(1 if failures else 0)
