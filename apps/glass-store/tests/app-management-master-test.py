#!/usr/bin/env python3
# Security batch955: Store must honour Settings Privacy >
# App Management master OFF before install/remove/update/
# route/remote/permission/queued/offload mutations.
# Browse/search/launch/check and System Update stay available.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
cpp = (root / "apps/glass-store/src/backend.cpp").read_text()
hdr = (root / "apps/glass-store/src/backend.h").read_text()
fails = []
def check(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok: fails.append(name)
def body(sig):
    i = cpp.find(sig)
    if i < 0: return ""
    j = cpp.find("\n}\n", i)
    return cpp[i:j] if j > i else cpp[i:]
check("exact master key read via sharedPrefBool default on",
      'sharedPrefBool(\n        QStringLiteral(\n            "privacy-cap-allow-apps-to-request-app-app-management"),\n        true)' in cpp
      or '"privacy-cap-allow-apps-to-request-app-app-management"' in cpp)
check("plain off note", "App Management is off in Settings" in cpp)
check("header exposes masterOn/refuse/property",
      "appManagementMasterOn" in hdr and "refuseIfMasterOff" in hdr)
for fn in ["install(const QString& remote", "uninstall(const QString& appId)",
           "applyUpdates()", "routeFile(const QString& rawPath)",
           "addRemote(const QString& name", "removeRemote(const QString& name)",
           "updateOne(const QString& appId)",
           "installApp(const QString& source",
           "reinstallApp(const QString& source",
           "removeApp(const QString& source",
           "updateApp(const QString& source",
           "setPermission(const QString& key"]:
    b = body("void StoreBackend::" + fn)
    check(f"{fn.split('(')[0]} gated before run/spawn",
          "refuseIfMasterOff()" in b and
          b.find("refuseIfMasterOff()") < min(
              [x for x in [b.find("run({"), b.find("run({m_pacman"),
                           b.find("m_permEditProc.start"),
                           b.find("startDetachedSanitized")] if x >= 0]
              or [len(b)]))
q = body("bool StoreBackend::startQueued")
check("queued app jobs gated, system-update exempt",
      "appManagementMasterOn()" in q and "system-update" in q
      and q.find("appManagementMasterOn()") < q.find('kind == QStringLiteral("install")'))
p = body("void StoreBackend::processQueue()")
check("auto queue leaves app jobs queued while off (no park)",
      "appManagementMasterOn()" in p)
o = body("void StoreBackend::reconcileOffloadTimer()")
check("offload timer removed while master off",
      "appManagementMasterOn()" in o and "removeUnits()" in o)
for fn in ["applySystemUpdate(bool", "checkUpdates()", "launchApp(const QString& appId)",
           "search(const QString& query)"]:
    b = body("void StoreBackend::" + fn)
    check(f"{fn.split('(')[0]} NOT gated (updates/browse stay)",
          "refuseIfMasterOff" not in b)
print(f"\n{len(fails)} failure(s)" if fails else "\nall pass")
sys.exit(1 if fails else 0)
