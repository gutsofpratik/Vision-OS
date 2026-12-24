#!/bin/sh
# Build + run the lock-marker load harness. Each phase is its
# own process under timeout: a FIFO hang counts as a failure
# instead of sticking the suite.
set -u
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$shell/src" \
    "$here/lockmarker-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/lockmarker-test" || exit 2
fail=0
for phase in normal fifo-marker fifo-crash-pid dangling garbage oversize; do
    if timeout 5 "$work/lockmarker-test" "$phase"; then
        echo "phase $phase PASS"
    else
        echo "phase $phase FAIL (rc=$?)"
        fail=1
    fi
done
[ "$fail" -eq 0 ] && echo "ALL PASS" || echo "FAILURES"
exit "$fail"
