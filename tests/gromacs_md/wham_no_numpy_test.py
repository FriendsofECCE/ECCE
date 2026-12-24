#!/usr/bin/env python3
"""ecce-umbrella's WHAM without numpy (#1167): it never imports it, and the
profile and its error, drawn with a fixed seed, are the stored numbers on every
system.  The profile's are those of the numpy version it replaced."""
import json
import math
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CLI = os.path.join(ROOT, "scripts", "ecce_umbrella.py")
FIX = os.path.join(ROOT, "tests", "apps", "fixtures", "umbrella-nacl")
# bin of 50: PMF and its error, kJ/mol
STORED = {2: (-1.8336876, 1.1968263),
          8: (-0.3533649, 1.1689506),
          14: (6.5894359, 1.2734308),
          20: (9.7020631, 1.0335264),
          26: (9.6806581, 0.8512983),
          32: (5.9845322, 0.7790677),
          38: (2.7341429, 0.7827458),
          44: (1.6590371, 0.9410351)}

fails = 0


def check(ok, what):
    global fails
    print(("ok    " if ok else "FAIL  ") + what)
    fails += not ok


with tempfile.TemporaryDirectory() as tmp:
    with open(os.path.join(tmp, "numpy.py"), "w") as h:
        h.write("raise ImportError('numpy is not to be used')\n")
    p = subprocess.run([sys.executable, CLI, "--json", "wham", "--bins", "50"]
                       + [os.path.join(FIX, "w%02d" % i) for i in range(1, 7)],
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                       env=dict(os.environ, PYTHONPATH=tmp))
r = json.loads(p.stdout)
check("error" not in r, "WHAM runs with numpy hidden: %s %s" % (r.get("error"), p.stderr[-300:]))
if "error" not in r:
    pmf, err = r["pmf_full"]["pmf"], r["pmf_full"]["error"]
    if "--print" in sys.argv:
        print({i: (round(pmf[i], 7), round(err[i], 7)) for i in range(2, 50, 6)
               if pmf[i] is not None and err[i] is not None})
    check(max(abs(pmf[i] - v[0]) for i, v in STORED.items()) < 1e-6, "the profile is the stored one")
    check(max(abs(err[i] - v[1]) for i, v in STORED.items()) < 1e-6, "and so is its error")
    check(all(v is None or math.isfinite(v) for v in pmf), "bins without data are null")
p = subprocess.run([os.environ.get("ECCE_NUMERICS", "ecce-numerics"), "wham"], input=b"solve 2.5 50 1 10 5 50 1\n",
                   stdout=subprocess.PIPE, stderr=subprocess.PIPE)
check(p.returncode == 1 and b"at least two windows" in p.stderr, "no windows: it says so and stops")
sys.exit(1 if fails else 0)
