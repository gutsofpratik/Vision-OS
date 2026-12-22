#!/usr/bin/env bash
# Guards for the Dec 22 apps/UI bug lane: percent-encoded file://
# sources, GlassSegmented root sync (no caller segSync timers),
# Clock timer gating, Notes type-to-create, Reminders label width.
set -uo pipefail
cd "$(dirname "$0")/../../.."
fail=0
bad() { echo "GUARD: $1"; fail=1; }

# Theme.fileUrl behaviour, extracted from the real source.
node -e '
const fs = require("fs");
const src = fs.readFileSync("apps/glass-ui/qml/Theme.qml", "utf8");
const m = src.match(/function fileUrl\(path\) \{[\s\S]*?\n    \}/);
if (!m) { console.error("fileUrl not found"); process.exit(1); }
eval(m[0]);
const cases = [
  ["/home/a b/c#d?.png", "file:///home/a%20b/c%23d%3F.png"],
  ["/tmp/100%.jpg", "file:///tmp/100%25.jpg"],
  ["", ""], [null, ""], [undefined, ""],
  ["file:///already%20encoded.png", "file:///already%20encoded.png"],
];
for (const [inp, want] of cases) {
  const got = fileUrl(inp);
  if (got !== want) { console.error(`fileUrl(${inp}) = ${got}, want ${want}`); process.exit(1); }
}' || bad "Theme.fileUrl encoding cases failed"

for f in apps/glass-photos/qml/Main.qml apps/glass-screenshot/qml/Main.qml \
         apps/glass-monitor/qml/Main.qml \
         apps/glass-settings/qml/Team1PersonalPane.qml; do
  grep -q '"file://" +' "$f" && bad "$f still concatenates unencoded file://"
  grep -q 'Theme.fileUrl' "$f" || bad "$f does not use Theme.fileUrl"
done
grep -q 'sourceSize.width: win.zoomScale > 0 ? 4096 : 2560' \
  apps/glass-photos/qml/Main.qml || bad "Photos stage sourceSize cap gone"

grep -q 'onVisibleChanged: if (seg.visible) seg._queueSync()' \
  apps/glass-ui/qml/GlassSegmented.qml || bad "GlassSegmented visible resync gone"
grep -q 'seg._queueSync(false)' apps/glass-ui/qml/GlassSegmented.qml \
  || bad "GlassSegmented deferred value sync gone"
for f in apps/glass-calendar/qml/Main.qml apps/glass-clock/qml/Main.qml; do
  grep -q 'segSync' "$f" && bad "$f re-added a segSync hack"
done

grep -q 'interval: win.tickFast ? 100 : 1000' apps/glass-clock/qml/Main.qml \
  || bad "Clock timer interval gate gone"
grep -q 'win.visibility !== Window.Minimized' apps/glass-clock/qml/Main.qml \
  || bad "Clock timer visibility gate gone"

grep -q 'function typeToCreate' apps/glass-notes/qml/Main.qml \
  || bad "Notes type-to-create gone"
grep -q 'width: parent.width - 96' apps/glass-reminders/qml/Main.qml \
  && bad "Reminders sidebar label back to fixed -96 truncation"


# Settings wheel must prefer angleDelta (Wayland discrete wheel
# delivers both deltas; pixelDelta-first clamped scroll dead).
if grep -rn 'pixelDelta.y !== 0' apps/glass-settings/qml/ >/dev/null; then
  bad "Settings wheel prefers pixelDelta again"
fi
grep -q '_recentlyScrolled' apps/glass-ui/qml/GlassScrollBar.qml \
  || bad "GlassScrollBar contentY-change visibility gone"
grep -q 'visible: bar.scrollable' apps/glass-ui/qml/GlassScrollBar.qml \
  || bad "GlassScrollBar hover hit-area not kept alive"
grep -q 'scanned > 200000' apps/glass-files/src/filesmodel.cpp \
  || bad "Files recursive search scan cap gone"

[ "$fail" = 0 ] && echo "ui guards OK"
exit $fail
