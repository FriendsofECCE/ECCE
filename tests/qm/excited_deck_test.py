#!/usr/bin/env python3
"""ai.ecceqm writes excited_states, excited_spin and excited_method from the Theory Details
dialog, leaves them out where ecce-qm refuses them, and the input checker
agrees with the engine about which decks those are."""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
PARSERS = os.path.join(ROOT, "scripts", "parsers")
USE = {"ES.Theory.TDDFT.Use": "1"}
Q = "ES.Theory.ECCEQM."
FULL = {Q + "ExcitedMethod": "Full (TD-DFT, TD-HF)"}
UNR = {Q + "Unrestricted": "1"}
# what, run type, multiplicity, settings, (states, spin, excited_method, method) in the deck
CASES = [
    ("default", "Energy", 1, USE, ("10", "singlet", None, "hf")),
    ("both", "GeoVib", 1, dict(USE, **{"ES.Theory.TDDFT.NStates": "4", "ES.Theory.TDDFT.Spin": "Singlets and triplets"}), ("4", "both", None, "hf")),
    ("triplets", "Geometry", 1, dict(USE, **{"ES.Theory.TDDFT.NStates": "2", "ES.Theory.TDDFT.Spin": "Triplets"}), ("2", "triplet", None, "hf")),
    ("left-over Unrestricted", "Energy", 1, dict(USE, **{Q + "Unrestricted": "1"}), ("10", "singlet", None, "hf")),
    ("no solvent chosen", "Energy", 1, dict(USE, **{Q + "Solvent": "None"}), ("10", "singlet", None, "hf")),
    ("not ticked", "Energy", 1, {"ES.Theory.TDDFT.Use": "0", "ES.Theory.TDDFT.NStates": "4"}, None),
    ("full", "Energy", 1, dict(USE, **FULL), ("10", "singlet", "full", "hf")),
    ("TDA chosen", "Energy", 1, dict(USE, **{Q + "ExcitedMethod": "Tamm-Dancoff (TDA, CIS)"}), ("10", "singlet", None, "hf")),
    ("full without states", "Energy", 1, FULL, None),
    ("restricted open shell", "Energy", 3, USE, None),
    ("unrestricted open shell", "Energy", 3, dict(USE, **UNR), ("10", "singlet", None, "uhf")),
    ("unrestricted open shell, full", "Energy", 2, dict(USE, **UNR, **FULL), ("10", "singlet", "full", "uhf")),
    ("broken symmetry", "Energy", 1, dict(USE, **{Q + "BrokenSymmetry": "1"}), ("10", "singlet", None, "uhf")),
    ("IVO", "Energy", 1, dict(USE, **{Q + "Virtuals": "Improved (IVO)"}), None),
    ("solvent", "Energy", 1, dict(USE, **{Q + "Solvent": "Water"}), None),
    ("IRC", "IRC", 1, USE, None)]
# lines added to a good deck -> the checker says the engine stops
REFUSED = ["multiplicity 3", "method rohf", "solvent water", "epsilon 4", "virtuals ivo", "runtype irc", "excited_states x"]
ACCEPTED = ["", "solvent none", "virtuals canonical", "method uhf", "multiplicity 3\nmethod uhf", "excited_method full"]


def run(work, name, *args):
    return subprocess.run([sys.executable, os.path.join(PARSERS, name)] + list(args), cwd=work,
                          capture_output=True, text=True, env=dict(os.environ, ECCE_HOME=ROOT))


def deck(work, runtype, mult, settings):
    shutil.copy(os.path.join(PARSERS, "ecceqm.tpl"), os.path.join(work, "t.tpl"))
    with open(os.path.join(work, "w.frag"), "w") as out:
        out.write("# frag\nnum_atoms: 3\ntitle: w\natom_info: symbol\natom_list:\n"
                  "O 0 0 0.1\nH 0 0.76 -0.47\nH 0 -0.76 -0.47\n")
    with open(os.path.join(work, "w.basis"), "w") as out:
        out.write("basis 6-31G*\nend\n")
    with open(os.path.join(work, "w.param"), "w") as out:
        out.write("Category: SCF\nTheory: HF\nRunType: %s\nCharge: 0\nChemSys.Multiplicity: %d\n" % (runtype, mult))
        out.writelines("%s: %s\n" % item for item in settings.items())
    p = run(work, "ai.ecceqm", "-p", "-f", "-b", "-n", "w", "-t", "t.tpl")
    if p.returncode:
        raise RuntimeError(p.stderr)
    with open(os.path.join(work, "t.tpl")) as text:
        return text.read()


def main():
    fails = 0

    def check(ok, what):
        nonlocal fails
        print("%-4s %s" % ("ok" if ok else "FAIL", what))
        fails += not ok

    with tempfile.TemporaryDirectory(prefix="ecce-qmdeck-") as work:
        for what, runtype, mult, settings, want in CASES:
            text = deck(work, runtype, mult, settings)
            words = dict(line.split(None, 1) for line in text.splitlines() if " " in line)
            got = tuple(words.get(k) for k in ("excited_states", "excited_spin", "excited_method"))
            check(got == (want[:3] if want else (None,) * 3), "%s: %s" % (what, got))
            if want:
                check(words["method"] == want[3], "%s: method %s" % (what, words["method"]))
        good = deck(work, "Energy", 1, USE)
        for lines, stops in [(l, True) for l in REFUSED] + [(l, False) for l in ACCEPTED]:
            with open(os.path.join(work, "c.qmin"), "w") as out:
                out.write(good.replace("write_orbitals", lines + "\nwrite_orbitals", 1))
            told = [l for l in run(work, "verifyinput", "-f", "c.qmin", "-c", "ECCE-QM").stdout.splitlines()
                    if l.startswith("BAD") and "excited_states" in l]
            check(bool(told) == stops, "checker, %s: %s" % (lines.replace("\n", ", ") or "as written", told))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
