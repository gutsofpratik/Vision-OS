#!/bin/sh
# Security batch990 input-monitoring-master test: real
# inputprivacy::inputMonitoringMasterOn() reading the shared
# store / legacy Settings copy, throwaway HOME per scenario.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(CDPATH= cd -- "$here/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$shell/src" -I"$shell/../common" \
    "$here/input-monitoring-master-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui) \
    -o "$work/input-monitoring-master-test"
run_case() {
    name=$1; shared=$2; legacy=$3
    d="$work/$name"; mkdir -p "$d/home" "$d/config/GlassOS"
    if [ "$shared" != none ]; then
        printf '[customize]\nprivacy-cap-allow-apps-to-request-app-input-monitoring=%s\n' \
            "$shared" > "$d/config/GlassOS/glass-ui.conf"
    fi
    if [ "$legacy" != none ]; then
        printf '[glass-settings-team1]\nprivacy-cap-allow-apps-to-request-app-input-monitoring=%s\n' \
            "$legacy" > "$d/config/GlassOS/glass-settings.conf"
    fi
    echo "== $name"
    HOME="$d/home" XDG_CONFIG_HOME="$d/config" \
        timeout 15 "$work/input-monitoring-master-test" "$name"
}
run_case unset none none
run_case on true none
run_case off false none
run_case legacy-off none false
run_case shared-on-legacy-off true false
run_case shared-off-legacy-on false true
echo "input-monitoring-master: ALL PASS"
