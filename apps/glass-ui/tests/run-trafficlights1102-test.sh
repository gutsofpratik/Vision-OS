#!/bin/sh
# batch1102: stage GlassUI QML-only module (no C++ types needed by
# TrafficLights/Theme/GlassContextMenu/GlassIcon/GlassPanel) and
# run the qmltestrunner harness offscreen. Harness is NOT VM.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$here/../../.." && pwd)
runner=$(command -v qmltestrunner || echo /usr/lib/qt6/bin/qmltestrunner)
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
mkdir -p "$work/imports/GlassUI" "$work/cache"
cp "$repo"/apps/glass-ui/qml/*.qml "$repo"/apps/glass-ui/qml/*.js \
   "$work/imports/GlassUI/"
{
  echo "module GlassUI"
  for f in "$work"/imports/GlassUI/*.qml; do
    n=$(basename "$f" .qml)
    case "$n" in GlassWindowCornerRect*) continue;; esac
    if [ "$n" = Theme ]; then echo "singleton Theme 1.0 Theme.qml"
    else echo "$n 1.0 $n.qml"; fi
  done
} > "$work/imports/GlassUI/qmldir"
python3 "$here/trafficlights1102-test.py"
XDG_CACHE_HOME="$work/cache" QT_QPA_PLATFORM=offscreen \
  "$runner" -import "$work/imports" -input "$here/tst_trafficlights1102.qml"
