#!/bin/sh
# Build + run the timer-sound harness (legacy tone mapping, bundled
# tone resolution, player command). Needs Qt6 Core dev files.
# Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(TMPDIR=/tmp mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/timer-sound-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/timer-sound-test"
# Sound-dir override is harness+temp only (batch521): copy tones.
mkdir -p "$work/sounds"
cp "$app"/sounds/*.wav "$work/sounds/"
"$work/timer-sound-test" "$work/sounds"
