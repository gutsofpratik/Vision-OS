#!/bin/sh
# Shell-integration OSC 7 encoding (security batch656): a
# directory name carrying BEL/ESC must not terminate the
# OSC 7 report and inject terminal escape sequences at
# every prompt; the file:// URL is percent-encoded per byte
# and decodes back to the exact cwd. Needs bash and python3;
# zsh/fish run when installed.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# Hostile + ordinary directory names (bytes, via python3).
python3 - "$work" <<'PY'
import os, sys
base = sys.argv[1]
os.makedirs(os.path.join(os.fsencode(base), b"a b#c%d\x07\x1b]2;PWNED\x07\xc3\xa9"))
os.makedirs(os.path.join(base, "plain-dir_1.0~x"))
PY
check() {
    # $1 label, $2 captured prompt bytes file, $3 expected cwd
    python3 - "$1" "$2" "$3" <<'PY'
import sys, urllib.parse
label, path, cwd = sys.argv[1], sys.argv[2], sys.argv[3]
data = open(path, "rb").read()
assert data.count(b"\x07") == 3, (label, "BEL count", data)
assert data.count(b"\x1b") == 3, (label, "ESC count", data)
assert b"PWNED" not in data or b"%1B%5D2%3BPWNED" in data, (label, data)
start = data.index(b"\x1b]7;file://") + len(b"\x1b]7;file://")
end = data.index(b"\x07", start)
url = data[start:end].decode("ascii")
host, _, encoded = url.partition("/")
decoded = urllib.parse.unquote_to_bytes("/" + encoded)
assert decoded == cwd.encode(), (label, decoded, cwd)
print(f"ok {label}: {url}")
PY
}
for kind in hostile plain; do
    if [ "$kind" = hostile ]; then
        dir=$(python3 -c 'import os,sys; print(os.fsdecode(os.path.join(os.fsencode(sys.argv[1]), b"a b#c%d\x07\x1b]2;PWNED\x07\xc3\xa9")))' "$work")
    else
        dir="$work/plain-dir_1.0~x"
    fi
    (cd "$dir" && bash -c 'source "$1"; __glass_terminal_prompt' _ \
        "$app/shell-integration/glass-terminal.bash") > "$work/out"
    check "bash-$kind" "$work/out" "$dir"
    if command -v zsh >/dev/null 2>&1; then
        (cd "$dir" && zsh -c 'source "$1"; __glass_terminal_precmd' _ \
            "$app/shell-integration/glass-terminal.zsh") > "$work/out"
        check "zsh-$kind" "$work/out" "$dir"
    fi
    if command -v fish >/dev/null 2>&1; then
        (cd "$dir" && fish -c 'source $argv[1]; __glass_terminal_prompt' \
            "$app/shell-integration/glass-terminal.fish") > "$work/out"
        check "fish-$kind" "$work/out" "$dir"
    fi
done
echo "shell-integration-test: ALL PASS"
