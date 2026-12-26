#!/bin/sh
# Build + run the calendar grid helpers backend harness. Needs Qt6
# Core/Qml/Network dev files (pkg-config) and moc. All state lands
# in a throwaway XDG_DATA_HOME; TMPDIR is honoured for the build.
# TZ pins the local zone (default Asia/Kolkata); the suite is
# written to pass under any TZ, e.g. TZ=America/New_York.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
"$moc" "$app/src/caldav.h" -o "$work/moc_caldav.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/gridhelpers-test.cpp" "$app/src/backend.cpp" \
    "$app/src/caldav.cpp" "$app/src/icalendar.cpp" \
    "$work/moc_backend.cpp" "$work/moc_caldav.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Network) \
    -o "$work/gridhelpers-test"
mkdir -p "$work/data" "$work/config"
TZ="${TZ:-Asia/Kolkata}" XDG_DATA_HOME="$work/data" \
    XDG_CONFIG_HOME="$work/config" "$work/gridhelpers-test"
