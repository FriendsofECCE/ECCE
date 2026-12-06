#!/bin/bash
for h in old wx; do
  echo "=== HOLD=$h"
  python3 tests/apps/tab_close_blank_test.py --hold $h 2>&1 | grep -E "ok  |FAIL|paintlog: paints|PASSED|FAILED"
done
