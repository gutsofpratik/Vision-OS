#!/bin/sh
# Build + run the process->app mapping harness. Needs Qt6 Core.
# Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/appmap-test.cpp" "$app/src/appmap.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/appmap-test"
"$work/appmap-test"
