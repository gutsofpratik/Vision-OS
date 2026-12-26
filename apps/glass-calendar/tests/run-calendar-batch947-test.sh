#!/bin/sh
set -e
cd "$(dirname "$0")/../../.."
exec python3 apps/glass-calendar/tests/calendar-batch947-test.py
