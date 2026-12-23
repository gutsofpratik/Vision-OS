#!/usr/bin/env bash
# CI-style checks for apps/* (glass-ui + all first-party app skeletons).
# qmllint when Qt tools exist; otherwise structural lint and SAYS SO.
# Never fakes a compile pass: no Qt6 in the sandbox = not compiled.
set -uo pipefail
cd "$(dirname "$0")/.."
fail=0
for app in apps/*/; do app=${app%/}
  echo "== $app"
  if command -v qmllint >/dev/null 2>&1; then
    qmllint "$app"/qml/*.qml || fail=1
  else
    echo "NOTE: qmllint not installed here — structural lint only, NOT a QML compile check."
    python3 scripts/qml_structural_lint.py "$app/qml" || fail=1
  fi
done
if cmake --find-package -DNAME=Qt6 -DCOMPILER_ID=GNU -DLANGUAGE=CXX -DMODE=EXIST >/dev/null 2>&1; then
  echo "Qt6 found: configuring glass-ui (apps need it installed first)"
  cmake -S apps/glass-ui -B /tmp/glass-ui-build -G Ninja >/dev/null || fail=1
else
  echo "NOTE: Qt6 not present — CMake configure skipped, C++ not compiled here."
fi
# Window-chrome / light-mode regression guards (Dec 20 audit: stale
# renders showed 4 traffic discs + white-on-white light glyphs; both
# root causes live in glass-ui, so pin them here):
#  * TrafficLights is EXACTLY 3 discs (red/yellow/green model entries,
#    no fourth/blue fullscreen disc — fullscreen is green-menu/F11).
#  * GlassIcon self-imports GlassUI so the C++ IconTint singleton
#    loads; without it every non-white glyph renders blank (invisible
#    toolbar/sidebar glyphs in light mode, blank Calculator delete).
tl=apps/glass-ui/qml/TrafficLights.qml
discs=$(grep -cE '\{ c: "#(ff5f57|febc2e|28c840)"' "$tl" || true)
if [ "$discs" != 3 ]; then
  echo "CHROME GUARD: $tl has $discs traffic-disc model entries, want exactly 3"; fail=1
fi
if grep -qE '\{ c: "#(0a84ff|007aff)"' "$tl"; then
  echo "CHROME GUARD: $tl re-added a blue fourth disc"; fail=1
fi
gi=apps/glass-ui/qml/GlassIcon.qml
grep -qx 'import GlassUI' "$gi" || { echo "CHROME GUARD: $gi lost its GlassUI self-import (IconTint will not load, light glyphs go blank)"; fail=1; }
grep -q 'IconTint.tintedSource' "$gi" || { echo "CHROME GUARD: $gi no longer tints via IconTint"; fail=1; }
# Calculator/Clock must follow Prefs.dark (they pinned Theme.dark=true,
# so light mode rendered identical to dark); Terminal's default
# profile must follow appearance when the user saved none.
for app in glass-calculator glass-clock; do
  grep -q 'Theme.dark = Prefs.dark' "apps/$app/qml/Main.qml" \
    || { echo "CHROME GUARD: $app no longer follows Prefs.dark"; fail=1; }
done
grep -q 'Theme.dark ? "graphite" : "glass-light"' apps/glass-terminal/qml/Main.qml \
  || { echo "CHROME GUARD: glass-terminal default profile no longer follows appearance"; fail=1; }
[ "$fail" = 0 ] && echo "chrome/light guards OK (3 discs, IconTint self-import, Calc/Clock/Terminal follow appearance)"
python3 scripts/sidebar-typing-guard-test.py || fail=1
for f in scripts/check-apps.sh packaging/*/PKGBUILD; do
  bash -n "$f" || { echo "bash -n FAILED: $f"; fail=1; }
done
echo "bash -n: app packaging OK"
exit $fail
