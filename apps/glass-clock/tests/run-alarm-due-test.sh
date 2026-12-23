#!/bin/sh
# Build + run the alarm-due harness. Needs Qt6 Core dev files.
# Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/alarm-due-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/alarm-due-test"
"$work/alarm-due-test"
