#!/bin/sh
# Build + run the dictation wtype-argument harness (batch691).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$shell/src" \
    "$here/dictationarg-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/dictationarg-test"
"$work/dictationarg-test"
