#!/usr/bin/env python3
"""ECCE-QM's ensemble refinement, input and parse side (#1590).

The deck from a staged ensemble.xyz, the Input Checker's verdict on it, and what
a stored refine run (tests/parsers/fixtures/ecceqm/h2o_refine, three members,
HF/STO-3G) gives the property store: the lowest member's energy, one structure
and one relative energy per member.
"""
import os
import re
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PARSERS = os.path.join(REPO, "scripts", "parsers")
FIXTURE = os.path.join(REPO, "tests", "parsers", "fixtures", "ecceqm", "h2o_refine.qmout")
sys.path.insert(0, os.path.join(REPO, "tests", "parsers"))
import ecceqm_point_orbitals_test as replayed  # noqa: E402

ENERGY = "Refine Ensemble (Energy)"
GEOMETRY = "Refine Ensemble (Geometry)"
WATER = [("O", "0", "0", "0.1173"), ("H", "0", "0.7572", "-0.4692"), ("H", "0", "-0.7572", "-0.4692")]
ENERGIES = ("0.00", "0.40", "1.10")
fails = 0


def check(ok, what):
    global fails
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def frames(members=None, comments=None):
    members = members or [WATER] * 3
    out = ""
    for k, atoms in enumerate(members):
        comment = comments[k] if comments else "member %d source_energy_kcal %s" % (k + 1, ENERGIES[k % 3])
        out += "%d\n%s\n" % (len(atoms), comment) + "".join("%s %s %s %s\n" % a for a in atoms)
    return out


def generate(runtype=ENERGY, ensemble=None, extra=()):
    """-> (deck or None, stderr)"""
    with tempfile.TemporaryDirectory(prefix="ecce-refine-") as work:
        def put(name, text):
            with open(os.path.join(work, name), "w") as out:
                out.write(text)
        with open(os.path.join(PARSERS, "ecceqm.tpl")) as tpl:
            put("t.tpl", tpl.read())
        put("w.frag", "# frag\nnum_atoms: 3\ntitle: w\natom_info: symbol\natom_list:\n" +
            "".join("%s %s %s %s\n" % a for a in WATER))
        put("w.basis", "basis STO-3G\n")
        put("w.param", "\n".join(["Category: SCF", "Theory: HF", "RunType: " + runtype, "Charge: 0",
                                  "ChemSys.Multiplicity: 1"] + list(extra)) + "\n")
        if ensemble is not None:
            put("ensemble.xyz", ensemble)
        p = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.ecceqm"), "-p", "-f", "-b", "-n", "w", "-t", "t.tpl"],
                           cwd=work, capture_output=True, text=True, env=dict(os.environ, ECCE_HOME=REPO))
        with open(os.path.join(work, "t.tpl")) as deck:
            return (None if p.returncode else deck.read()), p.stderr


def verdict(deck):
    with tempfile.TemporaryDirectory(prefix="ecce-refine-") as work:
        path = os.path.join(work, "x.qmin")
        with open(path, "w") as out:
            out.write(deck)
        return subprocess.run([sys.executable, os.path.join(PARSERS, "verifyinput"), "-f", path, "-c", "ECCE-QM"],
                              capture_output=True, text=True, env=dict(os.environ, ECCE_HOME=REPO)).stdout


def main():
    deck, err = generate(ensemble=frames(), extra=["ES.Runtype.ECCEQM.RefineWindow: 5"])
    check(deck is not None and re.search(r"^runtype refine_energy$", deck, re.M), "Energy: runtype refine_energy %s" % err)
    check(deck and re.search(r"^refine_window 5$", deck, re.M), "the window is written")
    members = re.findall(r"^member (\d+) source_energy_kcal (\S+)$", deck or "", re.M)
    check(members == [("1", "0.00"), ("2", "0.40"), ("3", "1.10")], "three member lines with their source energies")
    block = re.search(r"^ensemble\n(.*?)^end$", deck or "", re.M | re.S)
    check(block and block[1].count("\n") == 12 and not re.search(r"^geometry$", deck, re.M),
          "an ensemble block of 3 x (member + 3 atoms) and no geometry block")
    plain, _ = generate(ensemble=frames())
    check(plain and "refine_window" not in plain, "no window set: not written")
    opt, err = generate(GEOMETRY, frames(), ["ES.Runtype.ECCEQM.MaxSteps: 40"])
    check(opt and re.search(r"^runtype refine_opt$", opt, re.M) and re.search(r"^maxsteps 40$", opt, re.M),
          "Geometry: runtype refine_opt with its step limit %s" % err)
    bare, _ = generate(ensemble=frames(comments=["a", "b", "c"]))
    check(bare and re.findall(r"^member (\d+)$", bare, re.M) == ["1", "2", "3"], "a frame without a source energy is just 'member K'")

    deck2, err = generate(ensemble=None)
    check(deck2 is None and "ensemble" in err.lower(), "no ensemble.xyz: said so")
    swapped = [WATER, [WATER[0], WATER[2], ("O",) + WATER[1][1:]], WATER]
    deck2, err = generate(ensemble=frames(swapped))
    check(deck2 is None and "member 2" in err, "another element order: said so")
    deck2, err = generate(ensemble=frames([WATER, WATER[:2], WATER]))
    check(deck2 is None and "member 2" in err, "a member with fewer atoms: said so")

    said = verdict(deck or "")
    check(deck and "BAD|" not in said and "3 members of 3 atoms" in said, "checker accepts the deck: %s" % said[:200].replace("\n", " "))
    broken = {
        "member with fewer atoms": re.sub(r"(member 2 .*\n.*\n.*\n).*\n", r"\1", deck or "", count=1),
        "member line without a number": (deck or "").replace("member 2 source_energy_kcal 0.40", "member two"),
        "unclosed ensemble": (deck or "").replace("\nend\n", "\n", 1) if (deck or "").count("\nend\n") else "",
        "another element in a member": re.sub(r" H ", " Xq ", deck or "", count=1),
        "refine_window 0": (deck or "").replace("refine_window 5", "refine_window 0"),
        "refine_window text": (deck or "").replace("refine_window 5", "refine_window wide"),
        "no ensemble block": re.sub(r"^ensemble\n.*?^end\n", "", deck or "", flags=re.M | re.S),
        "ensemble with runtype energy": (deck or "").replace("refine_energy", "energy"),
    }
    for what, text in broken.items():
        check(text != deck and "BAD|" in verdict(text), "checker: BAD on %s" % what)

    recs, _ = replayed.records(FIXTURE)
    check(len(recs.get("GEOMTRACE", [])) == 3, "stored refine run: 3 GEOMTRACE frames (got %d)" % len(recs.get("GEOMTRACE", [])))
    rel = [r["flat"]["values"].split()[0] for r in recs.get("CONFREL", [])]
    check(len(rel) == 3 and float(rel[0]) == 0 and float(rel[2]) > float(rel[1]) > 0, "CONFREL: 3 relative energies, lowest first %s" % rel)
    te = [r["flat"]["values"].split()[0] for r in recs.get("TE", [])]
    check(len(te) == 1 and abs(float(te[0]) + 74.9644140925) < 1e-8, "TE: the lowest member's energy only %s" % te)
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
