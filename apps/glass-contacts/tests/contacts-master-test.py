#!/usr/bin/env python3
# Security batch935: Contacts must honour Settings Privacy >
# Contacts master OFF. Contacts has no portal table, so Settings
# enforces OFF against nothing (saved choice only); native
# glass-contacts never read the switch, so opening it still
# loaded contacts.json, search exposed every name/email/phone,
# and save/remove still rewrote the store.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
backend = (root / "apps/glass-contacts/src/backend.cpp").read_text()
header = (root / "apps/glass-contacts/src/backend.h").read_text()
fails = []
def check(ok, label):
    print(("PASS " if ok else "FAIL ") + label)
    if not ok: fails.append(label)

check("customize/privacy-cap-allow-apps-to-request-app-contacts" in backend,
      "exact Settings Contacts master key read")
check("GlassWallpaper::sharedGet" in backend, "shared store read first")
check("glass-settings-team1/" in backend, "legacy Settings copy second")
check("contactsMasterOn" in backend, "contactsMasterOn helper exists")
check("Contacts is off in Settings" in backend, "plain master-off note surfaced")
check("ensureLoaded" in backend and "m_loaded" in header,
      "gated load tracked so re-enable reloads before any persist")

for fn, markers in [
    ("ContactsBackend::ContactsBackend", ["loadList"]),
    ("QVariantList ContactsBackend::contacts()", ["return m_contacts"]),
    ("QVariantList ContactsBackend::search", ["return m_contacts", "contains"]),
    ("QString ContactsBackend::saveContact", ["persist()"]),
    ("void ContactsBackend::removeContact", ["persist()"]),
]:
    start = backend.find(fn)
    check(start >= 0, fn + " exists")
    body = backend[start:].split("\n}", 1)[0] if start >= 0 else ""
    gate = body.find("contactsMasterOn")
    for marker in markers:
        act = body.find(marker)
        check(gate >= 0 and (act < 0 or gate < act),
              fn + " gate runs before " + marker)
# save/remove must reload a gated store before persist, else
# re-enabling then saving would overwrite contacts.json.
for fn in ["QString ContactsBackend::saveContact",
           "void ContactsBackend::removeContact"]:
    start = backend.find(fn)
    body = backend[start:].split("\n}", 1)[0] if start >= 0 else ""
    check(0 <= body.find("ensureLoaded") < body.find("persist()"),
          fn + " ensureLoaded before persist")

print(f"\n{len(fails)} FAIL" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
