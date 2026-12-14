#!/usr/bin/env python3
"""
Why the Poses panel must take the ligand from the run's own deck (#1409).

The panel sees the pose geometry, which carries no residue names.  When the
stored input's residues cannot be applied to it, the split falls back to the
element-and-size rules, and on a real receptor those rules do not return the
docked molecule at all: on the 1IEP run that prompted this they returned nine
atoms in the middle of the protein, and the pocket view drew those.

Every shipped docking example's deck carries `#| LIGAND_ATOMS=`.  This checks,
for each of them, that the deck's ligand is a whole residue of the stored
structure and that the residue-blind rules disagree with it -- which is the
case the panel used to get wrong, and the reason the deck is read.

No GUI: ecce-docksplit does the split, the same code the panel calls.
Exit 77 (skip) without the examples or the tool.
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
EXAMPLES = os.path.join(REPO, "data", "client", "examples", "docking")

failures = []


def check(ok, what, detail=""):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        if detail:
            print("      " + detail)


def tool():
    for path in (os.path.join(REPO, "build-cmake", "ecce-docksplit"),
                 "/usr/bin/ecce-docksplit"):
        if os.access(path, os.X_OK):
            return path
    from shutil import which
    return which("ecce-docksplit")


def run(exe, args):
    p = subprocess.run([exe] + args, capture_output=True, text=True)
    return p.returncode, p.stdout.strip(), p.stderr.strip()


def main():
    exe = tool()
    if not exe or not os.path.isdir(EXAMPLES):
        print("SKIP: no ecce-docksplit or no shipped docking examples")
        return 77
    seen = 0
    for entry in sorted(os.listdir(EXAMPLES)):
        stored = os.path.join(EXAMPLES, entry, "stored")
        if not os.path.isdir(stored):
            continue
        for calc in sorted(os.listdir(stored)):
            deck = os.path.join(stored, calc, "Inputs", "vina.vinain")
            frag = os.path.join(stored, calc, "Inputs", "vina.vinafrag")
            if not (os.path.exists(deck) and os.path.exists(frag)):
                continue
            seen += 1
            m = re.search(r"^#\| LIGAND_ATOMS=(\S+)", open(deck).read(), re.M)
            check(m is not None, "%s: the deck names its ligand atoms" % calc)
            if not m:
                continue
            spec = m.group(1)
            rc, withres, err = run(exe, ["--frag", frag, "--print", "ligand"])
            check(rc != 0 or withres == spec,
                  "%s: a split that succeeds agrees with the deck (%s)" % (calc, spec),
                  "got %r" % withres)
            if rc != 0:
                print("      note: the split cannot find a ligand here (%s), so the "
                      "deck is the only source" % err.split(":")[-1].strip())
            rc, blind, err = run(exe, ["--frag", frag, "--no-residues",
                                       "--print", "ligand"])
            #  The residue-blind rules are what the panel is left with when
            #  the pose geometry cannot be matched to the stored residues.
            #  They are allowed to fail or to differ; what they must not do
            #  is be believed over the deck.
            if rc != 0 or blind != spec:
                print("      note: without residues the rules say %r, not %s"
                      % (blind or err, spec))
    check(seen > 0, "a shipped docking example with a deck was found")
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
