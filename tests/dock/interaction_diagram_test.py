#!/usr/bin/env python3
"""
What would a 2-D ligand-interaction diagram show for a pose?  (#1295)

    ./interaction_diagram_test.py <build directory>

InteractionDiagram::build() names the receptor residues that interact with
the ligand, says by what kind, and places them on the page.  This compiles a
small driver (testInteractionDiagram.C) against the build tree's libraries
and checks the answer on two inputs: a hand-built case with an exact answer
(one hydrogen bond, one hydrophobic contact) and 1IEP, the ABL kinase with
imatinib, whose binding site is textbook.

The layout must be reproducible, so the driver is run twice and the output
compared; and it must be legible, so no two residue labels may sit closer
than one label width.

The build directory is an argument and not guessed: a runner that quietly
skips when it cannot find a library passes everywhere and tests nothing.
"""

import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
FIXTURE = os.path.join(HERE, "fixtures", "1iep.pdb")

LABEL = 3.0          # Options::label; two labels need 2*LABEL between centres


def fail(msg):
    print("FAIL  %s" % msg)
    return 1


def run(exe, args):
    out = subprocess.run([exe] + args, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if out.returncode != 0:
        print(out.stderr.decode("utf-8", "replace"))
        raise SystemExit(fail("driver exited %d on %r" % (out.returncode, args)))
    return out.stdout.decode().splitlines()


def residues(lines):
    """name number chain -> dict of the printed key=value fields."""
    found = {}
    for line in lines:
        if not line.startswith("residue "):
            continue
        parts = line.split()
        key = (parts[1], int(parts[2]), parts[3])
        fields = {}
        rest = line.split(" kind=", 1)[1]
        fields["kind"] = rest.split(" contacts=")[0]
        for tok in rest.split():
            if "=" in tok and not tok.startswith("kind="):
                k, v = tok.split("=", 1)
                fields[k] = v
        found[key] = fields
    return found


def check_synthetic(exe):
    bad = 0
    lines = run(exe, ["--synthetic"])
    got = residues(lines)
    ser = got.get(("SER", 10, "A"))
    leu = got.get(("LEU", 11, "A"))
    if ser is None:
        bad += fail("synthetic: the serine is not reported at all")
    elif ser["kind"] != "hydrogen bond":          # "hydrogen bond" splits on the space
        bad += fail("synthetic: serine is %r, expected a hydrogen bond" % ser["kind"])
    elif ser["hbatoms"] == "0":
        bad += fail("synthetic: the hydrogen bond names no ligand atom")
    if leu is None:
        bad += fail("synthetic: the leucine is not reported at all")
    elif leu["kind"] != "hydrophobic":
        bad += fail("synthetic: leucine is %r, expected hydrophobic" % leu["kind"])
    if "hydrogens 1" not in lines:
        bad += fail("synthetic: the structure has hydrogens but none were seen")
    return bad


def check_1iep(exe):
    bad = 0
    lines = run(exe, [FIXTURE, "STI", "A"])
    if run(exe, [FIXTURE, "STI", "A"]) != lines:
        bad += fail("1iep: two runs of the same pose gave different diagrams")
    got = residues(lines)
    if not got:
        return fail("1iep: no interactions found at all")

    # Imatinib in ABL: the gatekeeper threonine and the DFG aspartate are in
    # every published picture of this complex.  (The hinge MET318 is not
    # checked: it touches too few ligand atoms to survive the 14-residue cap.)
    for name, number in (("THR", 315), ("ASP", 381)):
        if (name, number, "A") not in got:
            bad += fail("1iep: %s%d is not among the interactions" % (name, number))
    # The cap has to bite here, and the best-first order has to hold.
    counts = [int(v["contacts"]) for v in got.values()]
    if counts != sorted(counts, reverse=True):
        bad += fail("1iep: residues are not in best-first order: %r" % counts)
    total = [int(line.split()[1]) for line in lines if line.startswith("total ")]
    if not total or total[0] <= len(got):
        bad += fail("1iep: %r residues in contact but %d shown; the cap did not bite"
                    % (total, len(got)))
    # The site is largely apolar; at least one of its packing residues must be
    # reported as such, or the hydrophobic test is not firing on real data.
    apolar = [k for k, v in got.items() if v["kind"] == "hydrophobic"]
    if len(apolar) < 3:
        bad += fail("1iep: only %d hydrophobic contacts, expected several" % len(apolar))
    # A crystal structure without hydrogens cannot support a hydrogen-bond
    # claim, and the diagram must not make one.
    if "hydrogens 0" not in lines:
        bad += fail("1iep: hydrogens reported in a structure that has none")
    if any(v["kind"] == "hydrogen bond" for v in got.values()):
        bad += fail("1iep: a hydrogen bond was marked without any hydrogen")
    if len(got) > 14:
        bad += fail("1iep: %d residues shown, above the shared cap" % len(got))

    sep = [float(line.split()[1]) for line in lines if line.startswith("minsep ")]
    if not sep:
        bad += fail("1iep: the driver printed no separation")
    elif sep[0] < 2 * LABEL - 1e-6:
        bad += fail("1iep: labels %.3f apart, closer than one label width %.1f"
                    % (sep[0], 2 * LABEL))
    return bad


def main():
    if len(sys.argv) < 2:
        return fail("usage: interaction_diagram_test.py <build directory>")
    build = sys.argv[1]
    libs = [os.path.join(build, name)
            for name in ("libeccedock.a", "libeccetdat.a", "libecceutil.a")]
    missing = [lib for lib in libs if not os.path.exists(lib)]
    if missing:
        return fail("%s is not a build directory with ECCE libraries (no %s)"
                    % (build, ", ".join(os.path.basename(m) for m in missing)))
    if not shutil.which("g++"):
        return fail("g++ is needed to build the driver")
    if not os.path.exists(FIXTURE):
        return fail("missing fixture %s" % FIXTURE)

    work = tempfile.mkdtemp(prefix="ecce-interaction-")
    # Linking the ECCE libraries drags in Ecce.C, which aborts without a home;
    # nothing in the analysis reads either, so a throwaway one will do.
    os.environ["ECCE_HOME"] = ROOT
    os.environ["ECCE_REALUSER"] = "interactiondiagram"
    os.environ["ECCE_REALUSERHOME"] = work
    try:
        exe = os.path.join(work, "testInteractionDiagram")
        cmd = ["g++", "-O1", "-std=c++17", "-w",
               "-ffunction-sections", "-fdata-sections",
               "-I", os.path.join(ROOT, "include"),
               "-o", exe,
               os.path.join(HERE, "testInteractionDiagram.C"),
               os.path.join(ROOT, "src", "dock", "InteractionDiagram.C"),
               os.path.join(ROOT, "src", "dock", "ResidueContacts.C"),
               os.path.join(ROOT, "src", "tdat", "chemistry", "LigandSelect.C"),
               "-Wl,--gc-sections"] + libs
        built = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if built.returncode != 0:
            return fail("driver did not build:\n%s"
                        % built.stdout.decode("utf-8", "replace"))
        bad = check_synthetic(exe) + check_1iep(exe)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    if bad:
        return 1
    print("PASS  interaction diagram: kinds, cap, separation, reproducible")
    return 0


if __name__ == "__main__":
    sys.exit(main())
