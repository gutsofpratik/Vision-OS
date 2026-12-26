#!/bin/sh
# Security batch995 accessibility-control-master test: real
# controlprivacy::accessibilityControlMasterOn() reading the
# shared store / legacy Settings copy, throwaway HOME each.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(CDPATH= cd -- "$here/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$shell/src" -I"$shell/../common" \
    "$here/accessibility-control-master-test.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui) \
    -o "$work/accessibility-control-master-test"
run_case() {
    name=$1; shared=$2; legacy=$3
    d="$work/$name"; mkdir -p "$d/home" "$d/config/GlassOS"
    if [ "$shared" != none ]; then
        printf '[customize]\nprivacy-cap-allow-apps-to-request-app-accessibility-control-=%s\n' \
            "$shared" > "$d/config/GlassOS/glass-ui.conf"
    fi
    if [ "$legacy" != none ]; then
        printf '[glass-settings-team1]\nprivacy-cap-allow-apps-to-request-app-accessibility-control-=%s\n' \
            "$legacy" > "$d/config/GlassOS/glass-settings.conf"
    fi
    echo "== $name"
    HOME="$d/home" XDG_CONFIG_HOME="$d/config" \
        timeout 15 "$work/accessibility-control-master-test" "$name"
}
run_case unset none none
run_case on true none
run_case off false none
run_case legacy-off none false
run_case shared-on-legacy-off true false
run_case shared-off-legacy-on false true
echo "accessibility-control-master: ALL PASS"
