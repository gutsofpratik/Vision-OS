#!/bin/sh
# Build + run the stopwatch-state harness. Needs Qt6 Core dev files.
# Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/stopwatch-state-test.cpp" "$app/src/stopwatchstate.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/stopwatch-state-test"
"$work/stopwatch-state-test"
