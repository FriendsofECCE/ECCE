#!/usr/bin/env python3
"""The Input Checker's warning about a stored potential one l too high (#1487).

For every potential of the library: the deck of NWChem that the old, shifted
form gives is reported, the deck of the library's own form is not (the
Stuttgart sets have no local part either).  Through the writer the program
uses, since that one leaves out terms with a coefficient of zero.
"""
import contextlib
import importlib.machinery
import importlib.util
import io
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
PARSERS = os.path.join(ROOT, "scripts", "parsers")
sys.path.insert(0, os.path.join(ROOT, "tools", "basissets"))
sys.dont_write_bytecode = True
import ecp_library as ecp  # noqa: E402

os.environ["ECCE_HOME"] = ROOT
os.environ["PYTHONDONTWRITEBYTECODE"] = "1"
MESSAGE = ("This calculation has a wrong effective core potential from an older "
           "ECCE. Choose the basis set again before you run it.")


def dump(symbol, atom, old):
    """What the program hands to the writers (TGBSConfig::print_potential)."""
    channels = [c[2] for c in atom["channels"]]
    if old:
        channels.insert(0, [])
    out = ["NumericalBasis", 'basis "ao basis" spherical print', "%s S" % symbol,
           "  1.0  1.0", "END", "ECP", "%s nelec %d" % (symbol, atom["ncore"])]
    for shell, rows in zip(["ul"] + list("spdfghi"), channels):
        out.append(" %s %s" % (symbol, shell))
        out += ["    %d  %.12f  %.12f" % row for row in rows]
    return "\n".join(out + ["END", "EndNumericalBasis", ""])


def deck(code, *atom):
    return subprocess.run([sys.executable, os.path.join(PARSERS, "std2" + code)],
                          input=dump(*atom), capture_output=True, text=True,
                          check=True).stdout


def main():
    loader = importlib.machinery.SourceFileLoader(
        "verifyinput", os.path.join(PARSERS, "verifyinput"))
    checker = importlib.util.module_from_spec(
        importlib.util.spec_from_loader("verifyinput", loader))
    loader.exec_module(checker)
    sys.path.insert(0, PARSERS)
    from rdStandardGBS import readStandardBS
    from wrNWChemGBS import wrNWChem
    def nwchem(*atom):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            wrNWChem(readStandardBS(io.StringIO(dump(*atom))))
        return out.getvalue()

    problems, checked, silent = [], 0, 0
    texts = {}
    for name in sorted(os.listdir(ecp.LIBRARY)):
        if not name.endswith(".POT"):
            continue
        for symbol, atom in ecp.read_pot(os.path.join(ecp.LIBRARY, name)).items():
            for old in (True, False):
                text = nwchem(symbol, atom, old)
                if text not in texts:
                    checker.findings[:] = []
                    checker.nwchemOldEcp(text.split("\n"))
                    texts[text] = [f.split("|")[3] for f in checker.findings]
                if texts[text] != ([MESSAGE] if old else []):
                    problems.append("%s %s, %s form: %s" % (
                        name, symbol, "old" if old else "library's", texts[text]))
                checked += 1
                silent += not old and " ul\n" not in text

    #  The whole program, as the Calculation Editor calls it.
    silver = ecp.read_pot(os.path.join(ecp.LIBRARY, "LANL2TZ.POT"))["Ag"]
    for code, writer, old, wanted in (("NWChem", "NWChem", True, 1),
                                      ("NWChem", "NWChem", False, 0),
                                      ("ORCA", "ORCA", True, 0),
                                      ("Gaussian-16", "Gaussian-16", True, 0)):
        path = os.path.join(os.environ.get("TMPDIR", "."), "oldecp%d.in" % os.getpid())
        with open(path, "w") as handle:
            handle.write("start ag\ngeometry units angstrom\n Ag 0 0 0\nend\n"
                         + deck(writer, "Ag", silver, old) + "task scf\n")
        try:
            out = subprocess.run([sys.executable, os.path.join(PARSERS, "verifyinput"),
                                  "-f", path, "-c", code], capture_output=True,
                                 text=True).stdout
        finally:
            os.remove(path)
        if out.count(MESSAGE) != wanted or "|" not in out:
            problems.append("%s, old=%s: %d messages, not %d"
                            % (code, old, out.count(MESSAGE), wanted))

    if not checked or not silent:
        problems.append("nothing was checked")
    print("\n".join(problems[:40]))
    print("%d decks, %d of them rightly without a local part, %d problems"
          % (checked, silent, len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
