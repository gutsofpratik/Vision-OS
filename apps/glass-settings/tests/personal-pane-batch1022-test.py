#!/usr/bin/env python3
"""Frontend batch1022: Testing batch1019 F1-F10, Team1PersonalPane."""
import pathlib, sys
R = pathlib.Path(__file__).resolve().parents[3]
q = (R / "apps/glass-settings/qml/Team1PersonalPane.qml").read_text()
fails = []
def chk(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)

chk("F1 add-controls keyboard/AT",
    "batch1022 F1" in q and 'Accessible.name: qsTr("Search Controls")' in q
    and "catRow.pick()" in q and "tile.pick()" in q
    and "Accessible.checked: tile.on" in q)
chk("F2 reset confirm + complete defaults + vpn shared key",
    "resetControlsDialog.open()" in q
    and '"menu-bar-airdrop-nearby-sharing": false' in q
    and '"menu-bar-stage-manager": false' in q
    and '"menu-bar-screen-mirroring": false' in q
    and '"menu-bar-timer": false' in q
    and '"menu-bar-weather": false' in q
    and '"menu-bar-time-machine-backup": false' in q
    and '"vpn-show-vpn-status-in-menu-bar": false' in q)
chk("F3 displays gating/mirror/mode-id/scale/labels",
    "ks.usable" in q and "mirrorTarget()" in q
    and "optionIds:" in q.split("%1 resolution").pop()[:800]
    and "scaleOptions()" in q
    and 'label: qsTr("%1 HDR")' in q
    and 'label: qsTr("%1 enabled")' in q)
chk("F4 file URL local path safe",
    "function localPathFromUrl" in q
    and q.count("root.localPathFromUrl(") >= 3
    and "decodeURIComponent(String(selected" not in q)
chk("F5 manual date validation",
    "function validManualDate" in q
    and "enabled: manualDateSheet.valid" in q
    and "maximumLength: 19" in q
    and 'Accessible.name: qsTr("Date and time' in q
    and "text.length >= 16" not in q)
chk("F6 appearance radio groups",
    "function stepRadio" in q and "thumb.pick()" in q
    and "gthumb.pick()" in q and "multiSw.pick()" in q
    and "Accessible.onPressAction: gthumb.pick()" in q)
chk("F7 update licence + header store",
    "Backend.autoUpdateCheck" in q.split("Automatic Updates").pop()[:900]
    and "usr/share/licenses" in q
    and q.count("Backend.snapshotStatus") == 1)
chk("F8 storage units/wrap/info/empty-trash",
    "function parseStorage" in q and "[0-9.]+/g" not in q
    and 'name: "info"; width: 15' not in q
    and "emptyTrashEnabled" in q)
chk("F9 notifications list/roving/slug",
    '"Health"' not in q.split("Application Notifications").pop()[:600]
    and "notifApps.length - 1" in q
    and "notifFocusIndex" in q
    and 'replace(/[^a-z0-9]+/g, "-")' in q.split("notifCol").pop())
chk("F10 RTL + label widths + sheet reset",
    "LayoutMirroring.enabled" in q
    and "onShownChanged" in q.split("id: addControlsSheet").pop()[:2000]
    and "appearanceLabelCol" in q)
print(f"{10-len(fails)}/10")
sys.exit(1 if fails else 0)
