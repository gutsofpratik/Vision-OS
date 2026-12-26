#!/bin/sh
# Frontend batch777 FormatChip (Testing batch774) static checks.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 "$here/formatchip-test.py"
