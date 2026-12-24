#!/bin/sh
# Build + run the first-run app-profile load harness (security
# batch476). Each phase is its own process under timeout: a FIFO
# hang counts as a failure instead of sticking the suite.
set -u
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
root=$(dirname -- "$shell")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" -I"$shell/src" -I"$root/common" "$shell/src/focusedapp.h" \
    -o "$work/moc_focusedapp.cpp" || exit 2
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra \
    -I"$shell/src" -I"$root/common" -I"$work" \
    -include QtCore/QVariant -include QtCore/QVariantList \
    "$here/appprofileload-test.cpp" \
    "$shell/src/focusedapp.cpp" \
    "$work/moc_focusedapp.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6DBus) \
    -o "$work/appprofileload-test" || exit 2
fail=0
for phase in normal fifo dangling symlink-victim symlink-zero \
             oversize user-edit pre-origin dir-symlink traversal; do
    if (ulimit -v 1048576; HOME="$work/home" \
        XDG_DATA_HOME="$work/home/.local/share" \
        QT_QPA_PLATFORM=offscreen DBUS_SESSION_BUS_ADDRESS=/dev/null \
        timeout 5 "$work/appprofileload-test" "$phase"); then
        echo "phase $phase PASS"
    else
        echo "phase $phase FAIL (rc=$?)"
        fail=1
    fi
done
[ "$fail" -eq 0 ] && echo "ALL PASS" || echo "FAILURES"
exit "$fail"
