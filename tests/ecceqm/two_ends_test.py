#!/usr/bin/env python3
"""ECCE-QM's transition-state search from a reactant and a product (#1480).

The deck from the staged neb_product.xyz/neb_guess.xyz, the Input Checker's
verdict on it, and what a real run (fixtures/ecceqm/hcn_ts_ends, HCN to HNC in
HF/STO-3G) gives the property store and the importer.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PARSERS = os.path.join(REPO, "scripts", "parsers")
FIX = os.path.join(REPO, "tests", "parsers", "fixtures", "ecceqm")
sys.path.insert(0, os.path.join(REPO, "tests", "parsers"))
import ecceqm_point_orbitals_test as replayed  # noqa: E402

ENDS = "Transition State (Two Ends)"
PRODUCT = [("C", "0.0", "0.0", "0.0"), ("N", "1.17", "0.0", "0.0"), ("H", "2.17", "0.0", "0.0")]
GUESS = [("C", "0.0", "0.0", "0.0"), ("N", "1.18", "0.0", "0.0"), ("H", "0.8", "1.2", "0.0")]
fails = 0


def check(ok, what):
    global fails
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def generate(runtype=ENDS, product=PRODUCT, guess=None, extra=()):
    """-> (deck or None, stderr)"""
    with tempfile.TemporaryDirectory(prefix="ecce-ends-") as work:
        def put(name, text):
            with open(os.path.join(work, name), "w") as out:
                out.write(text)
        shutil.copy(os.path.join(PARSERS, "ecceqm.tpl"), os.path.join(work, "t.tpl"))
        put("w.frag", "# frag\nnum_atoms: 3\ntitle: w\natom_info: symbol\natom_list:\n"
                      "C 0.0 0.0 0.0\nN 1.15 0.0 0.0\nH -1.07 0.0 0.0\n")
        put("w.basis", "basis STO-3G\n")
        put("w.param", "\n".join(["Category: SCF", "Theory: HF", "RunType: " + runtype, "Charge: 0",
                                  "ChemSys.Multiplicity: 1"] + list(extra)) + "\n")
        for name, atoms in (("neb_product.xyz", product), ("neb_guess.xyz", guess)):
            if atoms:
                put(name, "%d\nfrom ECCE\n" % len(atoms) + "".join("%s %s %s %s\n" % a for a in atoms))
        p = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.ecceqm"), "-p", "-f", "-b", "-n", "w", "-t", "t.tpl"],
                           cwd=work, capture_output=True, text=True, env=dict(os.environ, ECCE_HOME=REPO))
        with open(os.path.join(work, "t.tpl")) as deck:
            return (None if p.returncode else deck.read()), p.stderr


def blocks(deck):
    return {name: [tuple(row.split()) for row in body.splitlines()]
            for name, body in re.findall(r"^(reactant|product|geometry)\n(.*?)^end$", deck or "", re.M | re.S)}


def verdict(deck):
    with tempfile.TemporaryDirectory(prefix="ecce-ends-") as work:
        path = os.path.join(work, "x.qmin")
        with open(path, "w") as out:
            out.write(deck)
        return subprocess.run([sys.executable, os.path.join(PARSERS, "verifyinput"), "-f", path, "-c", "ECCE-QM"],
                              capture_output=True, text=True, env=dict(os.environ, ECCE_HOME=REPO)).stdout


def main():
    plain, err = generate()
    b = blocks(plain)
    check(sorted(b) == ["product", "reactant"] and b["product"] == PRODUCT and b["reactant"][2][1] == "-1.07",
          "without a guess: reactant and product, no geometry %s" % err)
    check(re.search("^runtype ts$", plain or "", re.M) and "ts_images" not in (plain or ""), "runtype ts, usual number of points not written")
    guessed, err = generate(guess=GUESS, extra=["ES.Runtype.TS.Images: 15", "ES.Runtype.TS.Mode: 2", "ES.Runtype.TS.HessianEvery: 3"])
    b = blocks(guessed)
    check(b.get("geometry") == GUESS and b.get("product") == PRODUCT, "with a guess: it is the geometry block %s" % err)
    check(re.search("^ts_images 15$", guessed or "", re.M) and re.search("^ts_hessian_every 3$", guessed or "", re.M)
          and "ts_mode" not in (guessed or ""), "its own settings, not those of the search from one structure")
    b = blocks(generate("Transition State (Opt-TS)", guess=GUESS)[0])
    check(list(b) == ["geometry"] and b["geometry"][2][1] == "-1.07", "Opt-TS ignores the files of the two ends")
    deck, err = generate(product=None)
    check(deck is None and "pick the product" in err, "no product: said so")
    deck, err = generate(product=[PRODUCT[0], PRODUCT[2], PRODUCT[1]])
    check(deck is None and "atom 2 is N in the reactant and H in the product" in err, "another atom order: said so")
    deck, err = generate(guess=GUESS[:2])
    check(deck is None and "TS guess 2" in err, "a guess with fewer atoms: said so")

    for deck, words in ((plain, "highest point of the path"), (guessed, "is a guess of the transition state")):
        said = verdict(deck)
        check("BAD|" not in said and words in said, "checker accepts it: %s" % words)
    swapped = re.sub(r"(product\n.*\n)(.*\n)(.*\n)", r"\1\3\2", plain)
    check("Atom 2 is N in the reactant and H in the product" in verdict(swapped), "checker: another atom order")
    check("product is missing" in verdict(re.sub(r"product\n(.*\n){3}end\n", "", plain)), "checker: one end only")
    check("need runtype ts" in verdict(plain.replace("runtype ts", "runtype energy")), "checker: another run type")

    out = os.path.join(FIX, "hcn_ts_ends.qmout")
    got, _ = replayed.records(out)
    with open(out) as text:
        path, _, search = text.read().partition("\nts_start ")
    # Without the path the output is that of a search from one structure.
    with tempfile.TemporaryDirectory(prefix="ecce-ends-") as work:
        alone = os.path.join(work, "alone.qmout")
        with open(alone, "w") as f:
            f.write(search.partition("\n")[2])
        one, _ = replayed.records(alone)
        check(got == one and {"TE", "GEOMTRACE", "VIBFREQ"} <= set(got),
              "the path adds nothing to the %d properties of a TS run" % len(got))
        for name in ("hcn_ts_ends.qmin", "hcn_ts_ends.qmout"):
            shutil.copy(os.path.join(FIX, name), work)
        p = subprocess.run([sys.executable, os.path.join(PARSERS, "ECCE-QM.expt"), "hcn_ts_ends.qmout"], cwd=work,
                           capture_output=True, text=True, env=dict(os.environ, ECCE_HOME=REPO))
        params = os.path.join(work, "hcn_ts_ends.param")
        text = open(params).read() if os.path.exists(params) else ""
        check(re.search(r"^RunType:\t" + re.escape(ENDS) + "$", text, re.M), "import: the run type %s" % p.stderr[-200:])
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
