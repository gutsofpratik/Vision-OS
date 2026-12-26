#!/usr/bin/env python3
"""Mirroring guard (Pratik Dec 23, 2026): KDE Connect as the
Vision mirroring app. Structural checks that the redesign is
real (daemon-backed, honest states), shipped everywhere it
must be, and never fakes a connected/mirroring phone."""
import os, re, sys
ROOT = os.path.join(os.path.dirname(__file__), "..", "..", "..")
def read(p):
    with open(os.path.join(ROOT, p)) as f: return f.read()
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond: fails.append(name)

qml = read("apps/glass-mirror/qml/Main.qml")
cpp = read("apps/glass-mirror/src/backend.cpp")
hdr = read("apps/glass-mirror/src/backend.h")
main = read("apps/glass-mirror/src/main.cpp")
cmake = read("apps/glass-mirror/CMakeLists.txt")
desk = read("apps/glass-mirror/data/org.glassos.Mirror.desktop")
meta = read("apps/glass-mirror/data/org.glassos.Mirror.metainfo.xml")
pkg = read("packaging/glass-mirror/PKGBUILD")
srcinfo = read("packaging/glass-mirror/.SRCINFO")

# App identity / presentation
check("window title Mirroring", 'title: qsTr("Mirroring")' in qml)
check("appId org.glassos.Mirror", "org.glassos.Mirror" in qml)
check("desktop Name=Mirroring", "Name=Mirroring" in desk)
check("desktop Exec glass-mirror", "Exec=/usr/bin/glass-mirror" in desk)
check("desktop icon alias", "Icon=org.glassos.Mirror" in desk)
check("metainfo id", "<id>org.glassos.Mirror</id>" in meta)
check("metainfo stock icon",
      '<icon type="stock">org.glassos.Mirror</icon>' in meta)
check("selected font in main", "glassApplyVisionFont()" in main)
check("no stock font family in QML",
      not re.search(r'font\.family:\s*"(?!Inter)', qml)
      and "SF Pro" not in qml and "Noto Sans" not in qml)
check("every Text names Theme.font",
      qml.count("Text {") == qml.count("font.family: Theme.font"))
check("flush frosted sidebar", "GlassSidebar" in qml
      and "sidebarPaneWidth: 248" in qml)
check("traffic lights in sidebar", "TrafficLights" in qml)
check("grouped sections", qml.count("GroupedSection") >= 4)
check("device list paired section", '"MY PHONE"' in qml and '"MY PHONES"' in qml)
check("device list nearby section", '"NEARBY"' in qml)
check("battery shown", "batteryText" in qml)
check("status pill text", "Connected" in qml
      and "Paired · Not reachable" in qml
      and "Nearby · Not paired" in qml)
check("empty state honest", "No phone found yet" in qml)
check("no-daemon state honest",
      "KDE Connect is not running" in qml)
check("mirror pane present", '"Screen Mirroring"' in qml)
check("mirror unavailable honest",
      "KDE Connect cannot mirror" in qml)
check("notifications toggle", '"notifications"' in qml)
check("clipboard toggle", '"clipboard"' in qml)
check("send file", "Send File…" in qml and "FileDialog" in qml)
check("send text", "Mirror.sendText" in qml)
check("ring + ping", "Mirror.ring" in qml
      and "Mirror.ping" in qml)
check("pair + unpair", "Mirror.pair" in qml
      and "Mirror.unpair" in qml)
check("status banner never silent", "Mirror.error" in qml
      and "Mirror.status" in qml)
check("menus real", "appMenus" in qml and "onMenuAction" in qml)
check("no fake connected default",
      "reachable: true" not in qml
      and "paired: true" not in qml)

# Backend reality
check("kdeconnect-cli trusted dirs",
      '"/usr/bin"' in cpp and "trustedExe" in cpp)
check("no PATH fallback for cli",
      # findExecutable only inside the batch331 harness gate,
      # canonical temp fake only; never a production fallback
      cpp.count("QStandardPaths::findExecutable") == 1
      and "GLASS_MIRROR_TEST_HARNESS" in cpp)
check("list devices", "--list-devices" in cpp)
check("list available", "--list-available" in cpp)
check("pair cli", "--pair" in cpp)
check("unpair cli", "--unpair" in cpp)
check("ping cli", "--ping-msg" in cpp)
check("ring cli", "--ring" in cpp)
check("share cli", "--share" in cpp)
check("share-text cli", "--share-text" in cpp)
check("battery via D-Bus",
      "org.kde.kdeconnect.device.battery" in cpp)
check("battery unknown -1", '"battery")] = -1' in cpp
      or '["battery"] = -1' in cpp
      or 'QStringLiteral("battery")] = -1' in cpp)
# batch558: daemon bus name is org.kde.kdeconnect (daemon is an
# interface, not a service) and charge/isCharging are
# properties, not methods -- the old call could never answer.
check("battery service + properties (batch558)",
      'QStringLiteral("org.kde.kdeconnect"),' in cpp
      and '"org.kde.kdeconnect.daemon"),' not in cpp
      and "org.freedesktop.DBus.Properties" in cpp
      and 'QStringLiteral("GetAll")' in cpp
      and 'QStringLiteral("isCharging")' in cpp
      and 'm[QStringLiteral("charging")] = charging' in cpp)
check("plugin config keys",
      "kdeconnect_notificationsEnabled" in cpp
      and "kdeconnect_clipboardEnabled" in cpp
      and "kdeconnect_shareEnabled" in cpp)
check("plugin re-read verify",
      "did not re-read as written" in cpp)
check("device id traversal guard",
      "^[A-Za-z0-9_-]+$" in cpp)
check("scrcpy only real mirror", "scrcpy" in cpp
      and "cannot mirror the phone screen" in cpp)
check("async cli (no GUI block)",
      "waitForFinished" not in cpp)
check("crash/nonzero honest",
      "QProcess::NormalExit" in cpp)
check("harness fixture hooks",
      "GLASS_MIRROR_KDECONNECT_CLI" in cpp
      and "GLASS_MIRROR_CONFIG_DIR" in cpp)
check("harness hooks gated + child env scrubbed (batch331)",
      "GLASS_MIRROR_TEST_HARNESS" in cpp
      and cpp.count("scrubbedEnvironment()") >= 4
      and "QProcess::startDetached(scrcpy" not in cpp)
check("singleton Mirror", "QML_NAMED_ELEMENT(Mirror)" in hdr)

# Stock KDE Connect hidden, daemon untouched
for name in ("app", "nonplasma", "sms"):
    d = read(f"apps/glass-mirror/data/org.kde.kdeconnect.{name}.desktop")
    check(f"stock {name} NoDisplay", "NoDisplay=true" in d)
check("overrides shadow via /usr/local",
      "/usr/local/share/applications" in cmake)
check("daemon autostart not overridden",
      not os.path.exists(os.path.join(
          ROOT, "apps/glass-mirror/data/"
                "org.kde.kdeconnect.daemon.desktop")))

# Packaging + shipped-set wiring
check("pkg depends kdeconnect", "'kdeconnect'" in pkg)
check("pkg optdepends scrcpy", "scrcpy:" in pkg)
check("srcinfo in sync basics",
      "pkgname = glass-mirror" in srcinfo
      and "depends = kdeconnect" in srcinfo)
check("profile ships glass-mirror",
      "\nglass-mirror\n" in "\n" + read("profile/packages.x86_64"))
for wf in (".github/workflows/packages.yml",
           ".github/workflows/iso-release.yml"):
    check(f"{wf} SHIPPED has glass-mirror",
          "glass-mirror\"" in read(wf))
check("glass-apps depends glass-mirror",
      "'glass-mirror'" in read("packaging/glass-apps/PKGBUILD"))
check("icon alias row",
      "org.glassos.Mirror\tapps/kdeconnect"
      in read("assets/icon-theme-src/aliases.tsv"))
check("trusted tool list",
      '"glass-mirror"' in read("shell/src/trustedtool.h"))
check("check-compile ships it",
      "glass-mirror" in read("scripts/check-compile.sh"))
check("validate runs this guard",
      "mirror-test.py" in read(".github/workflows/validate.yml"))

print(f"mirror-test: {n - len(fails)}/{n} checks")
for f in fails: print("FAIL", f)
sys.exit(1 if fails else 0)
