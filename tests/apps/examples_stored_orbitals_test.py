#!/usr/bin/env python3
"""A stored example whose results.h5 says "no MO coefficients" has no MO
property either (#1282).

Pure Python.  When the stored copy holds Props/MO, the orbitals were parsed,
and a results.h5 written without them gives no Density Map and no MO
composition from the pre-parsed copy.  The `checks` attribute is read as
bytes, as h5py is not a build dependency.
"""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EXAMPLES = os.environ.get("ECCE_EXAMPLES_DIR") or os.path.join(
    ROOT, "data", "client", "examples")

NO_MOS = b"no orbitals (no MO coefficients)"


def faulty(h5_bytes, calc):
    """True if this results.h5 lost orbitals its calculation has."""
    if NO_MOS not in h5_bytes:
        return False   # the IRC note ("belong to the transition state") is by design
    if not os.path.exists(os.path.join(calc, "Props", "MO")):
        return False
    # Archives made before the IRC note carry the old wording; an IRC import
    # (IRCGEOM) hides its TS orbitals on purpose (#751).
    return not os.path.exists(os.path.join(calc, "Props", "IRCGEOM"))


def selftest():
    import tempfile
    with tempfile.TemporaryDirectory() as d:
        os.makedirs(os.path.join(d, "Props"))
        open(os.path.join(d, "Props", "MO"), "w").close()
        assert faulty(b"ok: no orbitals (no MO coefficients)", d)
        assert not faulty(b"ok: no orbitals (the orbitals belong to the "
                          b"transition state of this IRC)", d)
        open(os.path.join(d, "Props", "IRCGEOM"), "w").close()
        assert not faulty(NO_MOS, d)   # old note on an IRC import


def main():
    selftest()
    bad, seen = [], 0
    for base, dirs, names in os.walk(EXAMPLES):
        if "results.h5" not in names or os.path.basename(base) != "Outputs":
            continue
        seen += 1
        calc = os.path.dirname(base)
        with open(os.path.join(base, "results.h5"), "rb") as f:
            if not faulty(f.read(), calc):
                continue
        bad.append((os.path.relpath(calc, EXAMPLES),
                    os.path.getsize(os.path.join(calc, "Props", "MO"))))
    for rel, size in bad:
        print("FAIL results.h5 has no orbitals, Props/MO has %d bytes: %s"
              % (size, rel))
    print("%d stored results.h5, %d without the orbitals of their Props/MO"
          % (seen, len(bad)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
