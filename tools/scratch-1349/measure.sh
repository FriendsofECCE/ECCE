#!/bin/bash
for h in old wx gdk none; do
  echo "=== HOLD=$h"
  python3 tests/apps/tab_close_blank_test.py --hold $h 2>&1 | grep -E "ok  |FAIL|px=|PASSED|FAILED|ECCE_TIMING release (painted|moveClient)"
done
