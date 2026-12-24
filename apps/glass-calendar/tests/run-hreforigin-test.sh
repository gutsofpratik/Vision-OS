#!/bin/sh
# Build + run the CalDAV href-origin harness (security batch436).
# Needs Qt6 Core/Network dev files (pkg-config) and moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/caldav.h" -o "$work/moc_caldav.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/hreforigin-test.cpp" "$app/src/caldav.cpp" \
    "$work/moc_caldav.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Network) \
    -o "$work/hreforigin-test"
"$work/hreforigin-test"
