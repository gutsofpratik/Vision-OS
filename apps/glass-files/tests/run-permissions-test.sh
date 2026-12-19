#!/bin/sh
# Build + run the permissions harness. Needs Qt6 Core dev files.
# Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/permissions-test.cpp" "$app/src/permissions.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/permissions-test"
"$work/permissions-test"
