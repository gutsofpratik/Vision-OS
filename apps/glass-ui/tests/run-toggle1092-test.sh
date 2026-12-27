#!/bin/sh
# Frontend batch1092: static guards always; runtime QML test when
# qmltestrunner + built GlassUI module are present (Arch/VM).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$here/../../.." && pwd)
python3 "$here/toggle1092-test.py"
prefix="$repo/build/prefix"
runner=$(command -v qmltestrunner || echo /usr/lib/qt6/bin/qmltestrunner)
if [ -x "$runner" ] && [ -d "$prefix/lib/qt6/qml" ]; then
    work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
    mkdir -p "$work/cache"
    LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
    XDG_CACHE_HOME="$work/cache" QT_QPA_PLATFORM=offscreen \
        "$runner" -import "$prefix/lib/qt6/qml" \
        -input "$here/tst_toggle1092.qml"
else
    echo "runtime QML test skipped: qmltestrunner/GlassUI build absent"
fi
