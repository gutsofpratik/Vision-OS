#!/bin/sh
# batch1177 GlassIconButton: static contract + QtTest real
# click/hover/drag/keyboard harness. The QtTest half needs
# qmltestrunner plus the GlassUI module built into
# <repo>/build/prefix, same contract as run-scrollbar-test.sh;
# without a prefix only the static half runs (and says so).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$here/../../.." && pwd)
python3 "$here/iconbutton-batch1177-test.py"
prefix="$repo/build/prefix"
if [ -d "$prefix/lib/qt6/qml/GlassUI" ]; then
    runner=$(command -v qmltestrunner || echo /usr/lib/qt6/bin/qmltestrunner)
    work=$(mktemp -d)
    trap 'rm -rf "$work"' EXIT
    mkdir -p "$work/cache"
    LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
    XDG_CACHE_HOME="$work/cache" QT_QPA_PLATFORM=offscreen \
        "$runner" -import "$prefix/lib/qt6/qml" \
        -input "$here/tst_iconbutton-batch1177.qml"
else
    echo "SKIP QtTest half: no built GlassUI prefix at $prefix"
fi
