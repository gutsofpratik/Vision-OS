#!/bin/sh
# Build + run the snapshot-load harness (security batch461).
# Needs Qt6 Core/Qml/Gui/Quick/Widgets/PrintSupport dev
# files (pkg-config) and moc; backend.cpp carries the syntax
# highlighter, hence Gui/Quick. Each phase runs under timeout
# so a FIFO/device hang is a FAIL, not a stuck suite.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/snapshotload-test.cpp" "$app/src/backend.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Qml Qt6Gui Qt6Quick Qt6Widgets Qt6PrintSupport) \
    -o "$work/snapshotload-test"
for phase in normal drift fifo-recovery fifo-session device oversize; do
    echo "== $phase"
    QT_QPA_PLATFORM=offscreen timeout 15 "$work/snapshotload-test" "$phase"
done
echo "ALL PASS"
