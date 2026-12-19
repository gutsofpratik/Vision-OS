#!/bin/sh
# Build + run the audio-description harness (spoken text builder +
# shared a11y pref reader). Needs Qt6 Core dev files; config stores
# point at a throwaway XDG_CONFIG_HOME.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/audiodescription-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/audiodescription-test"
XDG_CONFIG_HOME="$work/config" "$work/audiodescription-test"
