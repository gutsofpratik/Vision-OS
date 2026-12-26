#!/bin/sh
# Run the spring-progress bar harness against
# qml/SpringProgress.qml. Needs qmltestrunner plus the GlassUI QML
# module built into <repo>/build/prefix (glass-ui first).
# Honours TMPDIR.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$here/../../.." && pwd)
prefix="$repo/build/prefix"
runner=$(command -v qmltestrunner || echo /usr/lib/qt6/bin/qmltestrunner)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/cache"
LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
XDG_CACHE_HOME="$work/cache" QT_QPA_PLATFORM=offscreen \
    "$runner" -import "$prefix/lib/qt6/qml" \
    -input "$here/tst_springprogress.qml"
