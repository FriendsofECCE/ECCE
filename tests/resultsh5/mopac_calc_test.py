#!/usr/bin/env python3
"""results.h5 of a stored MOPAC calculation with and without its mopac.aux (#690).

    tests/resultsh5/mopac_calc_test.py <ecce-results>

The stored ammonia example with the .aux of the same run: orbitals, force
constants and an energy in hartree.  A file that is missing, cut off, of
another molecule, structure or method must leave exactly what the parsed
output alone gives.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CALC = os.path.join(ROOT, "data/client/examples/getting-started/mopac-ammonia/stored/ammonia")
FIX = os.path.join(HERE, "fixtures")


def main():
    cli = os.path.abspath(sys.argv[1])
    tmp = tempfile.mkdtemp(prefix="mopac-calc-")
    env = dict(os.environ, ECCE_HOME=os.environ.get("ECCE_HOME") or ROOT, HOME=tmp,
               ECCE_REALUSERHOME=tmp, ECCE_REALUSER="resultsh5")
    failed = 0

    def check(ok, what):
        nonlocal failed
        failed += not ok
        print(("ok:   " if ok else "FAIL: ") + what)

    def write(aux):
        """The arrays of the file made with this .aux, its bytes, and the line."""
        calc = os.path.join(tmp, "ammonia")
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(CALC, calc, ignore=shutil.ignore_patterns(".DAV"))
        out = os.path.join(calc, "Outputs")
        os.remove(os.path.join(out, "results.h5"))
        if aux is not None:
            with open(os.path.join(out, "mopac.aux"), "wb") as f:
                f.write(aux)
        data = []
        for _ in range(2):                      # as a Reconnect or a second Re-parse does
            r = subprocess.run([cli, "write", calc], env=env, capture_output=True, text=True)
            with open(os.path.join(out, "results.h5"), "rb") as f:
                data.append(f.read())
        check(data[0] == data[1], "written twice, the same bytes")
        dump = subprocess.run([cli, "dump", os.path.join(out, "results.h5")], env=env,
                              capture_output=True, text=True).stdout
        return dump, r.stdout + r.stderr

    def numbers(dump, name):
        m = re.search("^" + re.escape(name) + r" (\d+)(.*)$", dump, re.M)
        return [float(x) for x in m.group(2).split()] if m else []

    with open(os.path.join(FIX, "mopac_ammonia.aux"), "rb") as f:
        good = f.read()
    try:
        plain, line = write(None)
        check(not numbers(plain, "mo/0/energy") and len(numbers(plain, "vib/0/frequency")) == 6,
              "without mopac.aux: six vibrations, no orbitals")
        check(abs(numbers(plain, "geometry/energy")[0] + 4.260478/627.509474) < 1e-9, "energy in hartree")
        full, line = write(good)
        check("from mopac.aux" in line, "mopac.aux used: " + line.strip()[-200:])
        check(len(numbers(full, "mo/0/energy")) == 7 and numbers(full, "hessian/0"), "7 orbitals and the force constants")
        check(numbers(full, "vib/0/frequency") == numbers(plain, "vib/0/frequency"), "the parsed vibrations stay")
        check(numbers(full, "geometry/coord") == numbers(plain, "geometry/coord"), "the geometry stays")

        def other(name):
            with open(os.path.join(FIX, name), "rb") as f:
                return f.read()
        moved = re.sub(rb"( ATOM_X_OPT:ANGSTROMS\[\d+\]=\s*\n)\s*\S+", rb"\g<1>   0.1500000000", good)
        heat = re.sub(rb"(HEAT_OF_FORMATION:KCAL/MOL=)\S+", rb"\g<1>-0.730000000000000D+01", good)
        check(moved != good and heat != good, "the altered files differ")
        for name, aux, why in (("cut off", good[:len(good)*2//3], "ends early"), ("empty", b"", "not a MOPAC"),
                               ("binary", bytes(range(256))*40, "not a MOPAC"),
                               ("of another molecule", other("mopac_ch2fcl.aux"), "structure"),
                               ("of another structure", moved, "structure"),
                               ("of another method", heat, "energy")):
            dump, line = write(aux)
            check(dump == plain, "mopac.aux " + name + ": the file is the one without it")
            check("not used" in line and why in line and tmp not in line and ".h5" not in line.split("not used")[1], "mopac.aux " + name + ": the reason is given: " + line.strip()[-160:])
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d failed" % failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
