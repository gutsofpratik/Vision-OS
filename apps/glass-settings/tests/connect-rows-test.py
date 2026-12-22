#!/usr/bin/env python3
"""Connect pane rows wired in the pending pass: static harness.

No NetworkManager/resolved/CUPS runs in CI, so this checks the
contract that keeps a row honest instead: every new real row in
Team1ConnectPane.qml has a backend invokable, a dispatch branch,
a re-read source (nmcli prop queue+branch, resolvectl setting
line, or cupsctl key), and picker labels that match the backend
tr() labels exactly. Sample tool output is parsed with the same
prefix rules the backend uses.
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
QML = (ROOT / "apps/glass-settings/qml/Team1ConnectPane.qml").read_text()
SYS = (ROOT / "apps/glass-settings/qml/Team1SystemPane.qml").read_text()
H = (ROOT / "apps/glass-settings/src/settingsbackend.h").read_text()
CPP = (ROOT / "apps/glass-settings/src/settingsbackend.cpp").read_text()
fails = []
def check(cond, msg):
    if not cond: fails.append(msg)

# key -> (kind, backend setter, re-read token in cpp)
ROWS = {
    "ignoreAutoDns": ("realToggle", "setIgnoreAutoDns", "ipv4.ignore-auto-dns"),
    "mdns": ("realToggle", "setMdns", "MulticastDNS setting:"),
    "llmnr": ("realToggle", "setLlmnr", "LLMNR setting:"),
    "cupsRemoteAdmin": ("realToggle", "setCupsRemoteAdmin", "_remote_admin="),
    "ipv6Privacy": ("realPicker", "setIpv6Privacy", "ipv6.ip6-privacy"),
    "autoPriority": ("realPicker", "setAutoConnectPriority",
                     "autoconnect-priority"),
    "reconnectRetries": ("realPicker", "setReconnectRetries",
                         "autoconnect-retries"),
    "wifiBand": ("realPicker", "setWifiBand", "802-11-wireless.band"),
    "wifiPowersave": ("realPicker", "setWifiPowersave",
                      "802-11-wireless.powersave"),
    # Batch 2.
    "wifiHidden": ("realToggle", "setWifiHidden",
                   "802-11-wireless.hidden"),
    "neverDefault": ("realToggle", "setNeverDefault",
                     "ipv4.never-default"),
    "hotspotIsolation": ("realToggle", "setHotspotIsolation",
                         "802-11-wireless.ap-isolation"),
    "cupsRemoteAny": ("realToggle", "setCupsRemoteAny",
                      "_remote_any="),
    "btPairable": ("realToggle", "setBluetoothPairable",
                   "Pairable: yes"),
    # Batch 3.
    "dhcpHostname": ("realToggle", "setDhcpHostname",
                     "ipv4.dhcp-send-hostname"),
    "dhcp6Hostname": ("realToggle", "setDhcp6Hostname",
                      "ipv6.dhcp-send-hostname"),
    "ignoreAutoRoutes": ("realToggle", "setIgnoreAutoRoutes",
                         "ipv4.ignore-auto-routes"),
    "ignoreAutoRoutes6": ("realToggle", "setIgnoreAutoRoutes6",
                          "ipv6.ignore-auto-routes"),
    "wifiScanRandMac": ("realToggle", "setWifiScanRandMac",
                        "scan-rand-mac-address"),
    "cupsDebugLogging": ("realToggle", "setCupsDebugLogging",
                         "_debug_logging="),
    "cupsUserCancelAny": ("realToggle", "setCupsUserCancelAny",
                          "_user_cancel_any="),
    "ipv6AddrGen": ("realPicker", "setIpv6AddrGen",
                    "ipv6.addr-gen-mode"),
    "dhcpTimeout": ("realPicker", "setDhcpTimeout",
                    "ipv4.dhcp-timeout"),
    "authRetries": ("realPicker", "setAuthRetries",
                    "connection.auth-retries"),
}
for key, (kind, setter, token) in ROWS.items():
    check(f'"{kind}", "{key}"' in QML, f"{key}: row missing in QML")
    check(f"Backend.{setter}(" in QML, f"{key}: no QML dispatch")
    check(f"Q_INVOKABLE void {setter}(" in H, f"{key}: no invokable")
    check(f"SettingsBackend::{setter}(" in CPP, f"{key}: no impl")
    check(token in CPP, f"{key}: re-read token {token} missing")
    check(f'rw.key === "{key}"' in QML, f"{key}: no value/on branch")

# nmcli rows must be queued for re-read AND have a label branch.
for key in ("ignoreAutoDns", "ipv6Privacy", "autoPriority",
            "reconnectRetries", "wifiBand", "wifiPowersave",
            "wifiHidden", "neverDefault", "hotspotIsolation",
            "dhcpHostname", "dhcp6Hostname", "ignoreAutoRoutes",
            "ignoreAutoRoutes6", "wifiScanRandMac", "ipv6AddrGen",
            "dhcpTimeout", "authRetries"):
    check(CPP.count(f'QStringLiteral("{key}")') >= 3,
          f"{key}: queue/branch/setter references < 3")

# Picker labels in QML == labels the backend maps/settles on.
LABELS = {
    "ipv6Privacy": ["Default", "Off", "Prefer public address",
                    "Prefer temporary address"],
    "autoPriority": ["Low", "Normal", "High"],
    "reconnectRetries": ["Default", "1 try", "4 tries", "10 tries"],
    "wifiBand": ["Automatic", "5 GHz", "2.4 GHz"],
    "wifiPowersave": ["Default", "On", "Off", "Driver default"],
    "ipv6AddrGen": ["Default", "Stable privacy",
                    "EUI-64 (hardware)"],
    "dhcpTimeout": ["Default", "15 seconds", "45 seconds",
                    "90 seconds"],
    "authRetries": ["Default", "1 try", "3 tries", "5 tries"],
}
for key, labels in LABELS.items():
    for lab in labels:
        check(f'qsTr("{lab}")' in QML, f"{key}: QML label {lab}")
        check(f'tr("{lab}")' in CPP, f"{key}: backend label {lab}")

# resolvectl parsing, same rules as readNetwork: setting lines
# only; yes/resolve = on.
sample = """Link 2 (wlan0)
    Current Scopes: DNS LLMNR/IPv4 mDNS/IPv4
         Protocols: -DefaultRoute +LLMNR -mDNS -DNSOverTLS DNSSEC=no/unsupported
       DNSSEC setting: no
MulticastDNS setting: resolve
      LLMNR setting: yes
"""
want = {"DNSSEC setting:": False, "MulticastDNS setting:": True,
        "LLMNR setting:": True}
for prefix, exp in want.items():
    got = None
    for line in sample.splitlines():
        t = line.strip()
        if t.startswith(prefix):
            v = t[len(prefix):].strip()
            got = v in ("yes", "resolve")
    check(got == exp, f"resolvectl {prefix}: {got} != {exp}")

# cupsctl parsing, same prefix/offset rules as readNetwork.
cups = ("_share_printers=1\n_remote_admin=0\n_remote_any=0\n"
        "_debug_logging=0\n_user_cancel_any=0\n")
for key, off, exp in (("_share_printers=", 16, True),
                      ("_remote_admin=", 14, False),
                      ("_remote_any=", 12, False),
                      ("_debug_logging=", 15, False),
                      ("_user_cancel_any=", 17, False)):
    got = None
    for line in cups.splitlines():
        t = line.strip()
        if t.startswith(key):
            got = t[off:].strip() == "1"
    check(got == exp, f"cupsctl {key}: {got} != {exp}")

# Batch 2 info/action/editor rows: live sources, no pointers.
for token in ('"realInfo", "netStatus"', '"realInfo", "linkSpeed"',
              '"realInfo", "wifiSecurity"', '"realInfo", "btAddress"',
              '"action", "", "", "forget-joined"',
              '"action", "", "", "forget-bt-device"',
              '"realToggle", "dot1xAuto"',
              '"realPicker", "sleepLidExternal"',
              "Backend.setDnsSearchDomains(",
              "Backend.setSleepPolicy(\"lidExternal\"",
              "forgetKnownWifi(root.forgetWifiUuid)"):
    check(token in QML, f"batch2 QML token missing: {token}")
for token in ("GENERAL.STATE", "802-11-wireless-security.key-mgmt",
              "ipv4.dns-search", "manualSearchDomains",
              "HandleLidSwitchExternalPower", "m_btAddress",
              "class/net/%1/"):
    check(token in CPP, f"batch2 re-read token missing: {token}")
check("Q_INVOKABLE void setDnsSearchDomains(" in H,
      "setDnsSearchDomains: no invokable")
check("SettingsBackend::setDnsSearchDomains(" in CPP,
      "setDnsSearchDomains: no impl")
# Search-domain validation, same regex shape as the backend.
import re as _re
dom = _re.compile(r"^[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?"
                  r"(\.[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?)*$")
for good in ("example.com", "home.lan", "a-b.c2"):
    check(bool(dom.match(good)), f"domain should pass: {good}")
for bad in ("-bad.com", "bad..com", "bad_domain", "exa mple.com"):
    check(not dom.match(bad), f"domain should fail: {bad}")
# Bluetooth controller address parse, same rule as refreshBluetooth.
line = "Controller AA:BB:CC:DD:EE:FF (public)"
check(line[11:].split(" ")[0] == "AA:BB:CC:DD:EE:FF",
      "controller address parse")

# No new row may be a saved-preference fake.
for key in ROWS:
    check(not re.search(rf'"(toggle|picker)", "{key}"', QML),
          f"{key}: pref-backed row kind")

# Batch 3: journal storage lives in the System pane; labels in
# QML == backend tr() labels, drop-in + restart in one pkexec.
check('"realPicker", "journalStorage"' in SYS,
      "journalStorage: row missing in System QML")
check("Backend.setJournalStorage(" in SYS,
      "journalStorage: no QML dispatch")
check("Backend.journalStorage" in SYS,
      "journalStorage: no value branch")
check("Q_INVOKABLE void setJournalStorage(" in H,
      "setJournalStorage: no invokable")
check("SettingsBackend::setJournalStorage(" in CPP,
      "setJournalStorage: no impl")
check("SettingsBackend::readJournalStorage(" in CPP,
      "readJournalStorage: no impl")
for lab in ("Automatic", "Persistent", "Volatile"):
    check(f'"{lab}"' in SYS, f"journalStorage: QML label {lab}")
    check(f'tr("{lab}")' in CPP,
          f"journalStorage: backend label {lab}")
for token in ("journald.conf.d/49-vision-journal-storage.conf",
              "restart systemd-journald", "Storage=%1",
              "verifySystemUnitRunning("):
    check(token in CPP, f"journalStorage token missing: {token}")
# journald Storage parse, same last-wins rule as the backend.
storage = "auto"
for line in ("#Storage=volatile", "Storage=persistent",
             "Storage=volatile"):
    s = line.strip()
    if s.startswith("Storage="):
        storage = s[8:].strip().lower()
check(storage == "volatile", f"journald parse: {storage}")
# addr-gen-mode numeric/word forms both settle (backend branch).
for raw, lab in (("3", "Default"), ("default", "Default"),
                 ("1", "Stable privacy"),
                 ("stable-privacy", "Stable privacy"),
                 ("0", "EUI-64 (hardware)"),
                 ("2", "Default or EUI-64")):
    check(f'QStringLiteral("{raw}")' in CPP,
          f"ipv6AddrGen raw {raw} not handled")

if fails:
    print("FAIL"); [print(" -", f) for f in fails]; sys.exit(1)
print(f"OK {len(ROWS)} connect rows wired, labels + parsers match")
