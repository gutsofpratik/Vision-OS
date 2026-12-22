#!/bin/sh
# Panel data layer harness: parsers/policy/latency (paneldata.h).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra \
    "$here/panel-data-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/panel-data-test"
"$work/panel-data-test"
