// Vision OS Mission Control hot corners (Dec 23 2026).
//
// KWin's [ElectricBorders] actions are a fixed stock enum --
// there is no value that names our glass-mission-control
// effect, and "Overview" there opens the grey stock effect
// Pratik rejected. So a corner set to Mission Control in
// Settings is written as ElectricBorders=None plus
//   [Script-glass-mission-control-edges]
//   TopLeft=MissionControl   (etc.)
// in kwinrc, and this script registers those corners as real
// KWin screen edges. That also fires over app windows, which
// the shell's desktop-surface hover (modifier mode) cannot.
//
// Enable in kwinrc:
//   [Plugins] glass-mission-control-edgesEnabled=true
// and install to share/kwin/scripts/glass-mission-control-edges
// (shell/CMakeLists.txt). Settings rewrites the config group
// and asks KWin to reconfigure; KWin reloads scripts whose
// config changed, and registerScreenEdge is re-run then.
//
// Activation mirrors System.missionControl() in the shell:
// the effect's "Mission Control" shortcut. If the effect
// registers no shortcut, toggleEffect is the contract
// fallback -- but callDBus from a script is fire-and-forget,
// so both are NOT sent (that would toggle twice). The
// shortcut is the primary contract; see systemcontroller.cpp.
var lastFiredMs = 0;
function fireMissionControl() {
    var now = Date.now();
    // Screen edges re-fire while the pointer rests in the
    // corner; without this Mission Control opens and closes
    // under the user's hand. Same 1.2 s as the shell hover.
    if (now - lastFiredMs < 1200)
        return;
    lastFiredMs = now;
    callDBus("org.kde.kglobalaccel", "/component/kwin",
             "org.kde.kglobalaccel.Component",
             "invokeShortcut", "Mission Control");
}

// KWin 6.8 scripts get no Electric* globals (guest log:
// "ElectricTopLeft is not defined", script dead). The
// ElectricBorder enum values are plain ints here, exactly
// as stock minimizeall registers them (kwin/effect/
// globals.h: Top=0 TopRight=1 Right=2 BottomRight=3
// Bottom=4 BottomLeft=5 Left=6 TopLeft=7).
var corners = [
    ["TopLeft", 7],
    ["TopRight", 1],
    ["BottomLeft", 5],
    ["BottomRight", 3]
];
for (var i = 0; i < corners.length; ++i) {
    var value = "";
    try {
        value = String(readConfig(corners[i][0], "None"));
    } catch (e) {
        value = "None";
    }
    // "Overview" is the legacy value: it means Mission
    // Control now, never the stock effect.
    if (value === "MissionControl" || value === "Overview") {
        // Guarded: one bad edge registration must not kill
        // the script (and with it the other corners).
        try {
            registerScreenEdge(corners[i][1],
                               fireMissionControl);
        } catch (e) {
        }
    }
}
