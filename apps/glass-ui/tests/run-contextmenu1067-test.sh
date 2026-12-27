#!/usr/bin/env bash
set -uo pipefail
cd "$(dirname "$0")/../../.."
python3 apps/glass-ui/tests/contextmenu1067-test.py
