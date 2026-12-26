#!/usr/bin/env python3
"""Control Centre rework guards (Pratik Dec 23, 2026).

Order: no press-and-hold in Control Centre -- simple click
toggles Wi-Fi/Bluetooth; hover chevron arrow opens the
available-devices list and must not toggle; no
"Not available" tiles -- connectivity is Wi-Fi + Bluetooth
only. These checks pin that grammar so a later batch
cannot quietly reintroduce hold/unavailable tiles.
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails = []
n = 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()

cc = read("shell/qml/ControlCentre.qml")
theme = read("shell/qml/Theme.qml")
slider = read("shell/qml/SliderLike.qml")
# User-visible strings only: strip // comments for label checks.
cc_code = re.sub(r"//.*", "", cc)

# 1. No press-and-hold machinery anywhere in CC.
for token in ("pressAndHold", "onPressAndHold", "holdable",
              "didHold", "holdP", "onHeld", "signal held",
              ".held()", "holdMs", "holdResetMs"):
    check(f"no hold token {token}", token not in cc)
check("no hold tokens in Theme",
      "holdMs" not in theme and "holdResetMs" not in theme)
check("no Hold instruction text",
      "Hold," not in cc_code and "press-and-hold" not in cc_code.lower()
      .replace("no press-and-press", ""))
check("accessible text names arrow route",
      "Click the arrow" in cc)

# 2. Click toggles, arrow expands (separate signals/areas).
check("capsule expanded signal", "signal expanded()" in cc)
check("expandable property", "property bool expandable" in cc)
check("arrow hit strip", "id: arrowArea" in cc)
check("arrow width 36", "width: 36" in cc)
check("arrow click expands only",
      "tile.expand()" in cc) # batch757 gated expand()
check("arrow above tile area (declared after)",
      cc.index("id: tileArea") < cc.index("id: arrowArea"))
check("arrow hover cancels dwell",
      "onEntered: tile.dwellCancel()" in cc)
check("chevron hover-reveal",
      'name: "chevron-right"' in cc
      and "arrowArea.containsMouse" in cc)
check("wifi click toggles", "System.setWifi(!System.wifiOn)" in cc)
check("bluetooth click toggles",
      "System.setBluetooth(!System.bluetoothOn)" in cc)
check("wifi arrow opens list", 'onExpanded: win.view = "wifi"' in cc)
check("bluetooth arrow opens list",
      'onExpanded: win.view = "bluetooth"' in cc)
check("focus arrow opens detail",
      'onExpanded: win.view = "focus"' in cc)
check("right key alias", "Qt.Key_Right" in cc) # batch757 Keys.onPressed
check("back returns main", 'onClicked: win.view = "main"' in cc)

# 3. Connectivity = Wi-Fi + Bluetooth only, no unavailable.
for token in ("AirDrop", "Screen mirroring", "Screen Cast",
              "Hotspot", "Not available", "isn't available",
              "nearby", "mirrorBtn", '"cast"', '"hotspot"'):
    check(f"no unavailable surface {token}", token not in cc_code)
check("no not-available in SliderLike",
      "Not available" not in slider)
check("catalogue wifi", '{ key: "wifi"' in cc)
check("catalogue bluetooth", '{ key: "bluetooth"' in cc)
check("catalogue no nearby/mirror",
      '{ key: "nearby"' not in cc and '{ key: "mirror"' not in cc)
# Batch757 (Testing754 F4/F5): subtitles name the joined
# SSID / connected device like macOS (On/Off fallback);
# availability gates activation only -- never dims, never
# an unavailable label (Dec 23 grammar kept).
check("wifi subtitle ssid or on/off",
      "System.wifiSsid" in cc and '"Off"' in cc)
check("bluetooth subtitle device or on/off",
      "bluetoothConnectedName" in cc)
check("detail subtitle parity",
      'slash: win.view !== "focus"' in cc)
check("wifi availability gated not dimmed",
      "available: System.wifiAvailable" in cc
      and "menuDisabledOpacity" not in cc)
check("bluetooth availability gated not dimmed",
      "available: System.bluetoothAvailable" in cc)

# 4. Device lists bound to the real backend.
for token in ("System.wifiNetworks", "System.bluetoothDevices",
              "System.scanWifi()", "System.scanBluetooth()",
              "System.connectWifi(", "System.connectBluetooth(",
              "System.disconnectBluetooth(",
              "Available networks", "Available devices",
              "No networks found.", "No devices found.",
              "Looking for networks", "Looking for devices",
              "component DeviceRow"):
    check(f"device list {token}", token in cc)
check("secured unknown routes to Settings",
      'win.openSettings("Wi-Fi")' in cc)
check("scan on entering wifi/bluetooth view",
      'if (win.view === "wifi") System.scanWifi()' in cc
      and 'else if (win.view === "bluetooth") System.scanBluetooth()'
      in cc)
check("list capped with Flickable",
      "Flickable" in cc and "Math.min(deviceCol.implicitHeight, 352)"
      in cc)
check("setter failures surface",
      '"network"' in cc and '"devices"' in cc)

# 5. Rest of CC kept (f-0057 grammar minus removed tiles).
for token in ("Now Playing", "Stage", "Dark Mode", "Screenshot",
              "Focus", "Display", "Sound", "Edit Controls"):
    check(f"kept control {token}", token in cc_code)

# 6. Photo corrections Dec 23 18:55/18:56: off never greys
# the tile, blue circle on / grey circle off, no shadow (Dec 24),
# Clear glass truly clear.
check("no disabled dimming in CC",
      "menuDisabledOpacity" not in cc)
check("tile opacity always full", cc.count("opacity: 1.0") >= 2)
check("no white/bare disc sites",
      "whiteDisc: true" not in cc and "bareDisc: true" not in cc)
check("on disc blue", "color: tile.on && tile.available\n                   ? Theme.accent : win.ccOffDisc" in cc)
check("shadow none (Dec 24)", "modelData * 0.32" not in cc
      and "color: Theme.pieceShadow" not in cc)
check("clear veil halved", "0.08 + 0.74 * tintT" in theme
      and "0.07 + 0.71 * tintT" in theme)
check("off disc grey", "Qt.rgba(0.52, 0.54, 0.57" in theme)
check("saturation enriches wallpaper", "ccSaturation: 1.22" in theme) # Dec 24 mac

print(f"{n - len(fails)}/{n} checks pass")
sys.exit(1 if fails else 0)
