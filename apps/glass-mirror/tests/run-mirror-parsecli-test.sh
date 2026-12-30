#!/bin/sh
# Backend batch733 harness: real MirrorBackend vs a fake
# kdeconnect-cli printing the daemon's real status phrases.
# Needs Qt6 Core/DBus/Qml dev files and moc.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cat > "$work/kdeconnect-cli" <<'EOF'
#!/bin/sh
case "$1" in
  --list-devices)
    echo "2 devices found"
    echo "- Pixel 8: pixel1 (paired and reachable)"
    echo "- Old Phone: oldphone2 (paired but not reachable)"
    ;;
  --list-available)
    echo "2 devices found"
    echo "- Pixel 8: pixel1 (paired and reachable)"
    echo "- Stranger: stranger3 (not paired)"
    ;;
esac
EOF
chmod +x "$work/kdeconnect-cli"
mkdir -p "$work/config" "$work/home"
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/mirror-parsecli-test.cpp" "$app/src/backend.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6DBus Qt6Qml) \
    -o "$work/mirror-parsecli-test"
GLASS_MIRROR_TEST_HARNESS=1 HOME="$work/home" GLASS_MIRROR_KDECONNECT_CLI="$work/kdeconnect-cli" \
    GLASS_MIRROR_CONFIG_DIR="$work/config" \
    "$work/mirror-parsecli-test"
