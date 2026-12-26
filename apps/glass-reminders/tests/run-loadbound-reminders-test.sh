#!/bin/sh
# Build + run the Reminders bounded-load harness (security batch401).
# Each scenario gets fresh throwaway XDG dirs and a hard timeout:
# a FIFO/devzero hang is a failure, not a stuck runner.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/loadbound-reminders-test.cpp" "$app/src/backend.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/loadbound-test"
for s in fifo devzero oversize drift valid; do
    echo "== $s"
    XDG_DATA_HOME="$work/data-$s" XDG_CONFIG_HOME="$work/config-$s" \
        timeout 15 "$work/loadbound-test" "$s"
done
