#!/bin/sh
# Build + run the protected-path / app-install harness.
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/install-safety-test.cpp" \
    "$app/src/pathsafety.cpp" "$app/src/appinstall.cpp" \
    "$app/src/contextmenu.cpp" "$app/src/archivebrowse.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/install-safety-test"
"$work/install-safety-test"
