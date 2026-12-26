#!/bin/sh
# Polkit auth-dialog text intake harness (polkittext.h).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra \
    "$here/polkit-text-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/polkit-text-test"
"$work/polkit-text-test"
