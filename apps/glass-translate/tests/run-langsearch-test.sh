#!/bin/sh
# Backend batch959 language-search fold harness: real
# GlassLanguages::search, Qt6 Core only.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/langsearch-test.cpp" "$app/src/languages.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/langsearch-test"
timeout 60 "$work/langsearch-test"
