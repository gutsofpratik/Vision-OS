#!/bin/sh
# batch1182 GlassPopupButton static contract test.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 "$here/popupbutton-batch1182-test.py"
