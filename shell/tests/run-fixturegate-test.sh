#!/bin/sh
# Batch511 fixture-gate unit test (helper only, no GUI).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
g++ -std=c++20 -fPIC -Wall -Wextra -I"$shell/src" \
    "$here/fixturegate-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) -o "$work/fixturegate-test"
mkdir -p "$work/home"
HOME="$work/home" "$work/fixturegate-test"
