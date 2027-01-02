#!/usr/bin/env python3
"""A basis set contracted for a relativistic Hamiltonian, given to ECCE-QM.

ECCE-QM has no relativistic Hamiltonian. With x2c-TZVPall, HI came out at
1.346 A (def2-TZVP: 1.616 A), because the set's contractions belong to the
X2C Hamiltonian. The library offers such sets (x2c-*, SARC-ZORA/DKH, *-DK,
*-DKH) to every code through the Basis Set Tool, so ai.ecceqm says
so as a generator warning: the Input Checker marks the deck's basis line
and the launch stops. Sets made for the usual Hamiltonian stay quiet.
"""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PARSERS = os.path.join(REPO, "scripts", "parsers")
fails = 0


def check(ok, what):
    global fails
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def generate(basis):
    """-> (rc, deck, stderr) for HI in B3LYP with the named set."""
    with tempfile.TemporaryDirectory(prefix="ecce-relbasis-") as work:
        def put(name, text):
            with open(os.path.join(work, name), "w") as out:
                out.write(text)
        shutil.copy(os.path.join(PARSERS, "ecceqm.tpl"), os.path.join(work, "t.tpl"))
        put("w.frag", "# frag\nnum_atoms: 2\ntitle: w\natom_info: symbol\natom_list:\n"
                      "H 0.0 0.0 0.0\nI 1.61 0.0 0.0\n")
        put("w.basis", "basis %s\nbasis_data\nend\n" % basis)
        put("w.param", "Category: DFT\nTheory: DFT\nRunType: Energy\nCharge: 0\n"
                       "ChemSys.Multiplicity: 1\nES.Theory.DFT.XCFunctionals: B3LYP\n")
        p = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.ecceqm"), "-p", "-f", "-b",
                            "-n", "w", "-t", "t.tpl"],
                           cwd=work, capture_output=True, text=True, env=dict(os.environ, ECCE_HOME=REPO))
        with open(os.path.join(work, "t.tpl")) as deck:
            return p.returncode, deck.read(), p.stderr


def warnings(err):
    """The generator warnings as DeckWriter reads them: (anchor, text)."""
    found = []
    for line in err.splitlines():
        head, sep, text = line.partition("]: ")
        if sep and head.startswith("ai.ecceqm warning ["):
            found.append((head[len("ai.ecceqm warning ["):], text))
    return found


def main():
    for name in ("x2c-tzvpall", "x2c-SVPall", "x2c-TZVPPall", "sarc-zora-tzvp", "sarc-dkh-tzvp",
                 "cc-pVTZ-DK", "aug-cc-pVTZ-DK Diffuse", "DZP-DKH", "SARC2-QZV"):
        rc, deck, err = generate(name)
        w = warnings(err)
        check(rc == 0, "%s: the deck is still written (rc %d)" % (name, rc))
        check(len(w) == 1 and "relativistic" in w[0][1], "%s: one warning that says why %r" % (name, err))
        # CalcEd marks the first deck line containing the anchor.
        check(bool(w) and any(w[0][0] in line for line in deck.splitlines() if line.startswith("basis ")),
              "%s: the warning marks the basis line" % name)
    # ANO-RCC works for light elements without DKH; it is not refused.
    for name in ("def2-TZVP", "def2-SVP", "6-31G*", "cc-pVDZ", "custom", "STO-3G", "ANO-RCC"):
        rc, deck, err = generate(name)
        check(rc == 0 and not warnings(err), "%s: no warning %r" % (name, err))
    if fails:
        sys.exit("FAIL: %d checks" % fails)
    print("PASS")


if __name__ == "__main__":
    main()
