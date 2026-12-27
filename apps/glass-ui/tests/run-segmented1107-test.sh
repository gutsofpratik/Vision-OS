#!/usr/bin/env bash
set -u
cd "$(dirname "$0")/../../.."
python3 apps/glass-ui/tests/segmented1107-test.py
