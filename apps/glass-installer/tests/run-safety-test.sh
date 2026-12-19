#!/bin/sh
# Build + run the installer safety.h harness. Needs Qt6 Core dev
# files (pkg-config). Header-only: no backend/moc needed.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/safety-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/safety-test"
"$work/safety-test"
