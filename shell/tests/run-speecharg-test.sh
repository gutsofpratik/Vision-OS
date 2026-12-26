#!/bin/sh
# Security batch686: shell speech argument guard (see
# speecharg-test.cpp). Qt6 Core only, no session bus.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$shell/src" \
    "$here/speecharg-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/speecharg-test"
"$work/speecharg-test"
