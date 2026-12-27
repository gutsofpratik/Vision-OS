#!/bin/sh
# batch1090 Screen Sharing dual-server state test.
set -eu
cd "$(dirname "$0")/../../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
g++ -std=c++20 -fPIC $(pkg-config --cflags Qt6Core) \
    apps/glass-settings/tests/screensharing-test.cpp \
    $(pkg-config --libs Qt6Core) -o "$out/screensharing-test"
"$out/screensharing-test"
