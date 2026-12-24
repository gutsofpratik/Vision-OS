#!/bin/sh
# Build + run the Messages sms/share-intake harness (security
# batch486). Needs Qt6 Core/Qml dev files (pkg-config) and moc.
# XDG dirs are throwaway, fresh per scenario.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/smsintake-test.cpp" "$app/src/backend.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Qml) \
    -o "$work/smsintake-test"
fail=0
run() {
    scenario=$1; shift
    echo "--- $scenario"
    MESSAGES_INTAKE_SCENARIO="$scenario" \
    XDG_DATA_HOME="$work/data-$scenario" \
    XDG_CONFIG_HOME="$work/config-$scenario" \
        "$work/smsintake-test" "$@" || fail=1
}
big=$(head -c 100000 /dev/zero | tr '\0' 'A')
run oversize "$big"
run bidi 'sms:+15551234567?body=invoice%E2%80%AEfdp%00%07.exe'
run recipient-only 'sms:+15551234567'
run smsto 'smsto:+15551234567:hi there'
run legit 'sms:+15551234567?body=hello%20there'
run shared-text 'line one
line two'
[ "$fail" -eq 0 ] && echo "smsintake: ALL PASS" || { echo "smsintake: FAILURES"; exit 1; }
