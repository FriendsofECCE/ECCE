#!/usr/bin/env python3
"""Every shipped ORCA example output carries its MOs (#1435).

Pure Python.  Without `%output Print[P_MOs] 1 end` ORCA prints no
"MOLECULAR ORBITALS" block, so the example stores no orbitals and the Viewer
has nothing to draw.  The copies under stored/ are the same text and skipped.
"""
import gzip
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EXAMPLES = os.environ.get("ECCE_EXAMPLES_DIR") or os.path.join(
    ROOT, "data", "client", "examples")

# Example output (relative to EXAMPLES) -> why it has no MOs.
NO_MOS = {
    "test/compare-forces/orca-water-forces-b3lyp/water_forces_b3lyp.out":
        "an EnGrad forces comparison; no orbitals are viewed",
}


def text(path):
    opener = gzip.open if path.endswith(".gz") else open
    with opener(path, "rt", errors="replace") as f:
        return f.read()


def main():
    bad, seen = [], 0
    for base, dirs, names in os.walk(EXAMPLES):
        if "stored" in dirs:
            dirs.remove("stored")
        for n in names:
            if not (n.endswith(".out") or n.endswith(".out.gz")):
                continue
            path = os.path.join(base, n)
            body = text(path)
            if "O   R   C   A" not in body[:20000]:
                continue
            seen += 1
            rel = os.path.relpath(path, EXAMPLES)
            if rel in NO_MOS or rel[:-3] in NO_MOS:
                continue
            if "\nMOLECULAR ORBITALS" not in body:
                bad.append(rel)
    for rel in bad:
        print("FAIL no MOLECULAR ORBITALS block:", rel)
    for rel in NO_MOS:
        if not os.path.exists(os.path.join(EXAMPLES, rel)):
            print("FAIL stale NO_MOS entry:", rel)
            bad.append(rel)
    print("%d ORCA example outputs, %d without MOs" % (seen, len(bad)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
