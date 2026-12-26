#!/usr/bin/env python3
# Security batch940: Calendar must honour Settings Privacy >
# Calendars master OFF. Calendars has no portal table, so Settings
# enforces OFF against nothing (saved choice only); native
# glass-calendar never read the switch, so opening it still loaded
# events.json + caldav.json, search/range exposed every event,
# add/update/remove/import/export and CalDAV sync still ran, and
# glass-calendard (fresh CalendarBackend + eventsInRange) still
# fired alert notifications naming event title/location.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
backend = (root / "apps/glass-calendar/src/backend.cpp").read_text()
header = (root / "apps/glass-calendar/src/backend.h").read_text()
daemon_cmake = (root / "apps/glass-calendar/daemon/CMakeLists.txt").read_text()
fails = []
def check(ok, label):
    print(("PASS " if ok else "FAIL ") + label)
    if not ok: fails.append(label)

check("customize/privacy-cap-allow-apps-to-request-app-calendars" in backend,
      "exact Settings Calendars master key read")
check("GlassWallpaper::sharedGet" in backend, "shared store read first")
check("glass-settings-team1/" in backend, "legacy Settings copy second")
check("calendarsMasterOn" in backend, "calendarsMasterOn helper exists")
check("Calendars is off in Settings" in backend, "plain master-off note surfaced")
check("ensureLoaded" in backend and "m_loaded" in header,
      "gated load tracked so re-enable reloads before any persist")
check("../../common" in daemon_cmake,
      "daemon build can find glasswallpaper.h (alert path gated too)")

# Every read/write/sync entry must gate before it touches the store.
for fn, markers in [
    ("CalendarBackend::CalendarBackend", ["loadList", "loadSyncState"]),
    ("QVariantList CalendarBackend::events()", ["return m_events"]),
    ("QVariantList CalendarBackend::eventsInRange", ["m_events"]),
    ("QVariantList CalendarBackend::search", ["m_events"]),
    ("QVariantList CalendarBackend::invitations", ["m_events"]),
    ("QVariantList CalendarBackend::conflicts", ["m_events"]),
    ("QString CalendarBackend::addEventEx", ["persist()"]),
    ("bool CalendarBackend::updateEventEx", ["persist()"]),
    ("void CalendarBackend::removeEventEx", ["persist()"]),
    ("QVariant CalendarBackend::exportIcs", ["m_events"]),
    ("QVariant CalendarBackend::importIcs", ["persist()"]),
    ("bool CalendarBackend::connectAccount", ["startSync"]),
    ("void CalendarBackend::removeAccount", ["persist()"]),
    ("void CalendarBackend::syncNow", ["startSync"]),
    ("bool CalendarBackend::respondToInvitation", ["persist()"]),
    ("void CalendarBackend::resolveConflict", ["persist()"]),
]:
    start = backend.find(fn)
    check(start >= 0, fn + " exists")
    body = backend[start:start + 9000] if start >= 0 else ""
    gate = body.find("calendarsMasterOn")
    for marker in markers:
        act = body.find(marker)
        check(gate >= 0 and (act < 0 or gate < act),
              fn + " gate runs before " + marker)
# Writes must reload a gated store before persist, else
# re-enabling then saving would overwrite events.json.
for fn in ["QString CalendarBackend::addEventEx",
           "bool CalendarBackend::updateEventEx",
           "void CalendarBackend::removeEventEx",
           "QVariant CalendarBackend::importIcs"]:
    start = backend.find(fn)
    body = backend[start:start + 9000] if start >= 0 else ""
    check(0 <= body.find("ensureLoaded") < body.find("persist()"),
          fn + " ensureLoaded before persist")

print(f"\n{len(fails)} FAIL" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
