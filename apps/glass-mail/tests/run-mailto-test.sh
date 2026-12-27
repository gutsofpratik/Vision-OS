#!/bin/sh
# Build + run the Mail mailto-intake harness (security batch411).
# Needs Qt6 Core/Qml dev files (pkg-config) and moc.
# Each scenario gets a throwaway XDG data dir and the mailto
# argument on argv, exactly as the scheme handler delivers it.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/mailto-test.cpp" "$app/src/backend.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Qml) \
    -o "$work/mailto-test"

fails=0
run() {
    scenario=$1; shift
    echo "== $scenario"
    GLASS_MAIL_TEST_SCENARIO="$scenario" \
    XDG_DATA_HOME="$work/data-$scenario" \
    XDG_CONFIG_HOME="$work/config-$scenario" \
        "$work/mailto-test" "$@" || fails=1
}

run normal 'mailto:alice@example.com?subject=Hello%20there&body=Line1%0ALine2'
run share 'mailto:?subject=Secret%20Title&body=note%20body'
run inject 'mailto:bob@example.com%0ABcc:%20evil@example.com?subject=Hi%0D%0ABcc:%20evil@example.com&body=x'
run toquery 'mailto:?to=carol@example.com&subject=Hi&body=x'
run ccbcc 'mailto:dan@example.com?cc=cc@example.com&bcc=bcc@example.com&subject=Hi&body=x'
run bidi 'mailto:eve@example.com?subject=invoice%E2%80%AEfdp.exe&body=x'
run multito 'mailto:alice@example.com?to=bob@example.com&to=carol@example.com&subject=Hi&body=x'
run casehname 'mailto:?TO=dan@example.com&Subject=Hello&Body=Text&CC=cc@example.com'
big=$(python3 -c 'print("mailto:frank@example.com?subject=Hi&body=" + "A" * 100000)')
run oversize "$big"
[ "$fails" -eq 0 ] && echo "ALL SCENARIOS PASS"
exit "$fails"
