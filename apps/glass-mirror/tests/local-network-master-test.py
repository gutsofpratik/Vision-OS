#!/usr/bin/env python3
# Security batch960: Mirroring must honour Settings Privacy >
# Local Network master OFF before LAN discovery/pair/ping/ring/
# send/plugin-enable/battery. Unpair, plugin-off and USB
# scrcpy mirroring stay available (revoking trust / wired).
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
cpp = (root / "apps/glass-mirror/src/backend.cpp").read_text()
hdr = (root / "apps/glass-mirror/src/backend.h").read_text()
fails = []
def check(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok: fails.append(name)
def body(sig):
    i = cpp.find(sig)
    if i < 0: return ""
    j = cpp.find("\n}\n", i)
    return cpp[i:j] if j > i else cpp[i:]
check("exact master key read default on",
      '"privacy-cap-allow-apps-to-request-app-local-network"' in cpp
      and "localNetworkMasterOn" in cpp)
check("shared store + legacy fallback mirrors Settings",
      '"customize/"' in cpp and "glass-settings-team1/" in cpp
      and '"glass-ui"' in cpp)
check("plain off note", "Local Network is off in Settings" in cpp)
check("header exposes masterOn/refuse/property",
      "localNetworkMasterOn" in hdr and "refuseIfMasterOff" in hdr)
for fn in ["refresh()", "pair(const QString& id)",
           "ping(const QString& id)", "ring(const QString& id)",
           "sendFile(const QString& id", "sendText(const QString& id"]:
    b = body("void MirrorBackend::" + fn)
    check(f"{fn.split('(')[0]} gated before runCli",
          "refuseIfMasterOff()" in b and "runCli" in b
          and b.find("refuseIfMasterOff()") < b.find("runCli"))
b = body("void MirrorBackend::setPlugin")
check("setPlugin enable gated, disable allowed",
      "refuseIfMasterOff()" in b and "if (on" in b
      and b.find("refuseIfMasterOff()") < b.find("ini.setValue"))
b = body("void MirrorBackend::fetchBattery")
check("fetchBattery gated before D-Bus call",
      "localNetworkMasterOn()" in b
      and b.find("localNetworkMasterOn()")
          < b.find("createMethodCall"))
b = body("void MirrorBackend::finishRefresh")
check("finishRefresh drops results if master flipped off",
      "localNetworkMasterOn()" in b)
check("unpair remains available", "refuseIfMasterOff" not in body("void MirrorBackend::unpair"))
b = body("void MirrorBackend::startMirror")
check("mirror checks privacy before using the reachable device list",
      0 <= b.find("refuseIfMasterOff()") < b.find("m_devices")
      and 'QStringLiteral("paired")' in b and 'QStringLiteral("reachable")' in b)
print(f"\n{len(fails)} failure(s)" if fails else "\nall pass")
sys.exit(1 if fails else 0)
