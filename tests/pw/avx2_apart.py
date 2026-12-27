#!/usr/bin/env python3
"""The object files compiled for AVX2 offer the linker nothing but their tables.

The linker keeps one copy of an inline or template function for the whole
program. If an AVX2 file offers one, an older processor may get it and stop
with an illegal instruction.
    avx2_apart.py NM OBJECT|OBJECT|..."""
import subprocess
import sys

nm, files = sys.argv[1], [f for f in sys.argv[2].split("|") if "kernels_avx2" in f]
if len(files) != 1:
    sys.exit("FAIL: one kernels_avx2 object expected, got %r" % files)
bad, tables = [], 0
for line in subprocess.run([nm, files[0]], check=True, capture_output=True, text=True).stdout.splitlines():
    kind, name = line.split()[-2:]
    if not (kind.isupper() or kind in "uvw") or kind in "UNA":
        continue    # local, or defined elsewhere
    if kind in "DRSB" and "ernels" in name:
        tables += 1
    elif name not in ("@feat.00", "__gxx_personality_v0", "DW.ref.__gxx_personality_v0"):
        bad.append(kind + " " + name)


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what)
    return ok


ok = check(tables > 0, "%d tables of kernels" % tables)
ok = check(not bad, "%d other shared symbols%s" % (len(bad), ": " + ", ".join(bad[:20]) if bad else "")) and ok
sys.exit(0 if ok else 1)
