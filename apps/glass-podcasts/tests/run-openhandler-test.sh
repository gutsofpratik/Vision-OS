#!/bin/sh
# Security batch66 handler-open harness: trusted xdg-open only,
# scrubbed env. Needs Qt6 Core dev + moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd); app=$(dirname -- "$here")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" "$here/openhandler-test.cpp" "$app/src/backend.cpp" "$work/moc_backend.cpp" $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Network) -o "$work/openhandler-test"
"$work/openhandler-test"
