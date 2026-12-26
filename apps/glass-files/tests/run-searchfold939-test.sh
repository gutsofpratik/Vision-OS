#!/bin/sh
# Backend batch939 Files search-fold harness: real
# SavedSearch::matches, Qt6 Core only.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/searchfold939-test.cpp" "$app/src/savedsearch.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/searchfold939-test"
timeout 60 "$work/searchfold939-test"
