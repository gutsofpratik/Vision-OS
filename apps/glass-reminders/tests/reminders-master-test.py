#!/usr/bin/env python3
# batch945: Reminders must honour Settings > Privacy > Reminders
# master OFF. Reminders has no portal table in kPrivacyCaps, so
# Settings enforces the switch against nothing; the native app
# (and glass-remindd) must read the shared-store key themselves.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (root / p).read_text()
backend = read("apps/glass-reminders/src/backend.cpp")
header = read("apps/glass-reminders/src/backend.h")
daemon = read("apps/glass-reminders/daemon/main.cpp")
daemon_cmake = read("apps/glass-reminders/daemon/CMakeLists.txt")
fails = []
def check(ok, msg):
    print(("PASS " if ok else "FAIL ") + msg)
    if not ok: fails.append(msg)

key = "customize/privacy-cap-allow-apps-to-request-app-reminders"
check(key in backend, "app reads the exact Reminders master key")
check(key in daemon, "daemon reads the exact Reminders master key")
check("GlassWallpaper::sharedGet" in backend, "shared store read first (app)")
check("GlassWallpaper::sharedGet" in daemon, "shared store read first (daemon)")
check("glass-settings-team1/" in backend, "legacy Settings copy second (app)")
check("glass-settings-team1/" in daemon, "legacy Settings copy second (daemon)")
check("remindersMasterOn" in backend, "remindersMasterOn helper exists (app)")
check("remindersMasterOn" in daemon, "remindersMasterOn helper exists (daemon)")
check("Reminders is off in Settings" in backend, "plain master-off note surfaced")
check("ensureLoaded" in backend and "m_loaded" in header,
      "gated load tracked so re-enable reloads before any persist")
check("../../common" in daemon_cmake,
      "daemon build can find glasswallpaper.h (alert path gated too)")
check("Qt6::Gui" in daemon_cmake, "daemon links Gui for glasswallpaper.h")

# Every read/write entry must gate before it touches the store.
for fn, markers in [
    ("RemindersBackend::RemindersBackend", ["loadList", "ensureLoaded"]),
    ("QVariantList RemindersBackend::items()", ["return m_items"]),
    ("QVariantList RemindersBackend::lists()", ["m_lists"]),
    ("QVariantMap RemindersBackend::counts()", ["m_items"]),
    ("QVariantList RemindersBackend::smartLists()", ["m_smartLists"]),
    ("QVariantList RemindersBackend::filtered", ["m_items"]),
    ("QVariantList RemindersBackend::subtasks", ["m_items"]),
    ("QString RemindersBackend::describeSmartList", ["m_smartLists"]),
    ("void RemindersBackend::persist()", ["saveList"]),
    ("QString RemindersBackend::addItem", ["persist()"]),
    ("void RemindersBackend::updateItem", ["persist()"]),
    ("void RemindersBackend::removeItem", ["persist()"]),
    ("void RemindersBackend::toggleDone", ["persist()"]),
    ("void RemindersBackend::clearDone", ["persist()"]),
    ("QString RemindersBackend::addSubtask", ["persist()"]),
    ("void RemindersBackend::addList", ["persist()"]),
    ("void RemindersBackend::removeList", ["persist()"]),
    ("QVariantMap RemindersBackend::createSmartList", ["persist()"]),
    ("QVariantMap RemindersBackend::deleteSmartList", ["persist()"]),
    ("QString RemindersBackend::addQuickItem", ["addItem"]),
]:
    start = backend.find(fn)
    check(start >= 0, fn + " exists")
    body = backend[start:start + 9000] if start >= 0 else ""
    gates = [g for g in (body.find("remindersMasterOn"),
                         body.find("ensureLoaded")) if g >= 0]
    gate = min(gates) if gates else -1
    for marker in markers:
        act = body.find(marker)
        check(gate >= 0 and (act < 0 or gate < act),
              fn + " gate runs before " + marker)
# Writes must reload a gated store before persist, else
# re-enabling then saving would overwrite reminders.json.
for fn in ["QString RemindersBackend::addItem",
           "void RemindersBackend::updateItem",
           "void RemindersBackend::removeItem",
           "void RemindersBackend::addList"]:
    start = backend.find(fn)
    body = backend[start:start + 9000] if start >= 0 else ""
    check(0 <= body.find("ensureLoaded") < body.find("persist()"),
          fn + " ensureLoaded before persist")
# Daemon: reload/tick/check/Status must gate before reading/firing.
for fn, markers in [
    ("void reload()", ["readBoundedStore", "reminders.json"]),
    ("void tick()", ["notify("]),
    ("int check()", ["a.title"]),
    ("Q_SCRIPTABLE QString Status()", ["m_alerts"]),
]:
    start = daemon.find(fn)
    check(start >= 0, "daemon " + fn + " exists")
    body = daemon[start:start + 6000] if start >= 0 else ""
    gate = body.find("remindersMasterOn")
    for marker in markers:
        act = body.find(marker)
        check(gate >= 0 and (act < 0 or gate < act),
              "daemon " + fn + " gate runs before " + marker)

print(f"\n{len(fails)} FAIL" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
