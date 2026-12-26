#!/bin/sh
# Security batch1010 full-disk-master test: real
# fulldiskprivacy::fullDiskAccessMasterOn() reading the
# shared store / legacy Settings copy, throwaway HOME each.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(CDPATH= cd -- "$here/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
    "$here/full-disk-master-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui) \
    -o "$work/full-disk-master-test"
run_case() {
    name=$1; shared=$2; legacy=$3
    d="$work/$name"; mkdir -p "$d/home" "$d/config/GlassOS"
    if [ "$shared" != none ]; then
        printf '[customize]\nprivacy-cap-allow-apps-to-request-app-full-disk-access=%s\n' \
            "$shared" > "$d/config/GlassOS/glass-ui.conf"
    fi
    if [ "$legacy" != none ]; then
        printf '[glass-settings-team1]\nprivacy-cap-allow-apps-to-request-app-full-disk-access=%s\n' \
            "$legacy" > "$d/config/GlassOS/glass-settings.conf"
    fi
    echo "== $name"
    HOME="$d/home" XDG_CONFIG_HOME="$d/config" \
        timeout 15 "$work/full-disk-master-test" "$name"
}
run_case unset none none
run_case on true none
run_case off false none
run_case legacy-off none false
run_case shared-on-legacy-off true false
run_case shared-off-legacy-on false true
echo "full-disk-master: ALL PASS"
