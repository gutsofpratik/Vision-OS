#!/bin/sh
# Build + run the TOTP core harness (RFC 4226/6238 vectors).
# Needs Qt6 Core dev files (pkg-config). TMPDIR is honoured so
# a full /tmp can be routed elsewhere.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" \
    "$here/totp-test.cpp" "$app/src/totp.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/totp-test"
"$work/totp-test"
