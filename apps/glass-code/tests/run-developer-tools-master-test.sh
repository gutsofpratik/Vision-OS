#!/bin/sh
# Security batch975 developer-tools-master test: real CodeBackend,
# throwaway HOME per scenario, python3 buffer that writes a marker
# in HOME if (and only if) it actually executes.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(CDPATH= cd -- "$here/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
    "$here/developer-tools-master-test.cpp" "$app/src/backend.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/developer-tools-master-test"
run_case() {
    name=$1; shared=$2; legacy=$3
    d="$work/$name"; mkdir -p "$d/home" "$d/data" "$d/config/GlassOS"
    if [ "$shared" != none ]; then
        printf '[customize]\nprivacy-cap-allow-apps-to-request-app-developer-tools=%s\n' \
            "$shared" > "$d/config/GlassOS/glass-ui.conf"
    fi
    if [ "$legacy" != none ]; then
        printf '[glass-settings-team1]\nprivacy-cap-allow-apps-to-request-app-developer-tools=%s\n' \
            "$legacy" > "$d/config/GlassOS/glass-settings.conf"
    fi
    echo "== $name"
    HOME="$d/home" XDG_DATA_HOME="$d/data" XDG_CONFIG_HOME="$d/config" \
        timeout 15 "$work/developer-tools-master-test" "$name"
    # run-buffer temp must not be left by a refused run
    if [ "$name" = off ] || [ "$name" = legacy-off ]; then
        if find "$d/data" -name 'run-buffer.*' | grep -q .; then
            echo "FAIL refused run left run-buffer temp"; exit 1
        fi
        echo "PASS refused run wrote no run-buffer temp"
    fi
}
run_case unset none none
run_case on true none
run_case off false none
run_case legacy-off none false
run_case off-edit false none
echo "developer-tools-master: ALL PASS"
