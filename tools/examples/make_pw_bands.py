#!/usr/bin/env python3
"""Run the ECCE-PW examples of General Chemistry, topic Metals, semiconductors and insulators.

    tools/examples/make_pw_bands.py ECCE_PW [NAME ...]

Each input is made by scripts/parsers/ai.eccepw from the settings below, as in the
Calculation Editor.  Input and output go to the example's folder, with a new
stamp; then run tools/examples/preparse.py genchem (docs/claude/codereg/
ecce-pw-examples-1191.md).
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tests/pw"), str(ROOT / "tools/examples")]
import ecce_input_test as pw  # noqa: E402
from preparse import stamp  # noqa: E402

TOPIC = ROOT / "data/client/examples/genchem/metals-semiconductors-insulators"
METAL = {"Theory.PW.Occupations": "Smearing (metal)", "Theory.PW.Degauss": 0.02}
# The measured lattice constants (Å); k-points per direction: a finer grid or the
# High cutoff moves the gap by less than 0.01 eV, for Al the Fermi level by 0.02 eV.
RUNS = {
    "aluminium_bands": (([("Al", [0, 0, 0])], pw.fcc(4.050)), 16, METAL),
    "silicon_bands": (([("Si", [0, 0, 0]), ("Si", [5.431 / 4] * 3)], pw.fcc(5.431)), 8, {}),
    "sodium_chloride_bands": (([("Na", [0, 0, 0]), ("Cl", [5.640 / 2] * 3)], pw.fcc(5.640)), 6, {}),
}


def main():
    program = str(Path(sys.argv[1]).resolve())
    for name in sys.argv[2:] or RUNS:
        structure, k, more = RUNS[name]
        settings = {"title": name, "Runtype.ECCEPW.Bands": 1, "Runtype.ECCEPW.Dos": 1}
        settings.update({"Theory.PW.KPointsNk%d" % i: k for i in (1, 2, 3)}, **more)
        with tempfile.TemporaryDirectory() as tmp:
            run = Path(tmp) / name
            text, said = pw.deck(run, structure, "Energy", settings)
            if text is None or said:
                sys.exit(said)
            for element, _ in structure[0]:
                shutil.copy(ROOT / "third_party/pseudodojo/pbe" / (element + ".upf"), run)
            done = subprocess.run([program, "--threads", "2", "x.epwin"], cwd=str(run), stdout=subprocess.PIPE,
                                  universal_newlines=True)
            if done.returncode:
                sys.exit(done.stdout[-600:])
        folder = TOPIC / ("eccepw-" + name)
        (folder / "stored" / name).mkdir(parents=True, exist_ok=True)
        (folder / (name + ".epwin")).write_text(text)
        (folder / (name + ".epwout")).write_text(done.stdout)
        (folder / "stored/stamp").write_text(stamp(folder / (name + ".epwout")) + "\n")
        print(name, [line.strip() for line in done.stdout.splitlines() if line.startswith(("  band gap", "Wall time"))])


if __name__ == "__main__":
    main()
