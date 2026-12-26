#!/bin/sh
# Security batch915: Microphone master OFF gate in Voice Memos.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 "$here/microphone-master-test.py"
