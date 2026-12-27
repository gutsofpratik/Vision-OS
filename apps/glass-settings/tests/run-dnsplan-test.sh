#!/bin/sh
# Build + run the both-families DNS plan harness
# (security batch1065). Needs Qt6 Core dev files.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/dnsplan-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/dnsplan-test"
"$work/dnsplan-test"
