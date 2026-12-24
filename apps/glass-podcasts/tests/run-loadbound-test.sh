#!/bin/sh
# Security batch381 subscriptions-store bounded-load harness.
# Needs Qt6 dev + moc. Each phase is timeout-guarded: a FIFO or
# /dev/zero store must not hang the constructor.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd); app=$(dirname -- "$here")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" "$here/loadbound-test.cpp" "$app/src/backend.cpp" "$work/moc_backend.cpp" $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Network) -o "$work/loadbound-test"
for phase in normal oversize fifo zero; do
    echo "== $phase"
    XDG_DATA_HOME="$work/data-$phase" timeout 15 "$work/loadbound-test" "$phase"
done
echo "ALL PASS"
