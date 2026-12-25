#!/usr/bin/env python3
"""The path "from the lattice" of ai.eccepw and ai.qe knows each smallest cell (#1523)."""
import os
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'scripts', 'parsers'))
from pw_lattice import path  # noqa: E402

bad = 0
lines = subprocess.run([sys.argv[1], '--print'], capture_output=True, text=True, check=True).stdout.splitlines()
for line in lines:
    name, rest = line.split(';')
    smaller, *numbers = rest.split()
    v = [float(x) for x in numbers]
    found = path([v[0:3], v[3:6], v[6:9]])
    if smaller != '1' or not found or found[0] != name:
        bad += 1
        print('FAIL', name, smaller, found and found[0])
print(len(lines), 'cells,', bad, 'failures')
sys.exit(1 if bad or len(lines) != 6 else 0)
