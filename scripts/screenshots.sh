#!/usr/bin/env bash
# Offscreen visual QA: render shell + every app to screenshots/*.png
# via the GLASS_SCREENSHOT hook (common/glassscreenshot.h). Requires a
# prior scripts/check-compile.sh run (binaries in build/<name>/<name>).
# Software rendering only -- this proves layout, not compositor glass,
# layer-shell placement, or frame pacing.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p screenshots build/home build/runtime
chmod 700 build/runtime
export QT_QPA_PLATFORM=offscreen
export QSG_RHI_BACKEND=software
export QML_IMPORT_PATH="$PWD/build/prefix/lib/qt6/qml"
export LD_LIBRARY_PATH="$PWD/build/prefix/lib"
export HOME="$PWD/build/home" XDG_RUNTIME_DIR="$PWD/build/runtime"
fail=0
for d in build/glass-*; do
    n="$(basename "$d")"; bin="$d/$n"
    [ -x "$bin" ] || continue
    rm -f "screenshots/$n.png" screenshots/"$n"-*.png
    set +e
    GLASS_SCREENSHOT="$PWD/screenshots/$n.png" timeout 15 "$bin" \
        > "build-logs/$n-screenshot.log" 2>&1
    rc=$?
    set -e
    count="$(ls screenshots/"$n"*.png 2>/dev/null | wc -l || true)"
    echo "$n: rc=$rc pngs=$count"
    { [ "$rc" = 0 ] && [ "$count" -ge 1 ]; } || fail=1
done
[ "$fail" = 0 ] && echo "ALL SCREENSHOTS SAVED" || { echo "SCREENSHOT FAILURES -- see build-logs/*-screenshot.log"; exit 1; }
