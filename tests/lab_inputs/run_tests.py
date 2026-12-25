#!/usr/bin/env python3
"""The Gaussian 16 inputs of a computational chemistry lab (#564, #762): a
Diels-Alder reaction (scan, frequencies, QST3, IRC), a hydrogen bond with NBO
charges, two Raman spectra.

steps/*.com are inputs that ran to the end.  Each is written again by ai.gauss16
from the settings a student chooses in the Calculation Editor, and must ask
Gaussian for the same calculation: route keywords, memory, checkpoint, charge,
the atoms of every structure in their order, and the scan line.

md/*.xml are the settings of a peptide pulled off its neighbour with GROMACS and
sampled in umbrella windows, md/*.mdp the run parameters of each step.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
PARSERS = os.path.join(ROOT, "scripts", "parsers")
STEPS = os.path.join(HERE, "steps")

# CalcEd writes only the settings that differ from the editor's own defaults.
COMMON = {
    "ES.Theory.DFT.XCFunctionals": "B3LYP (hybrid)",
    "ES.Theory.DFT.Dispersion": "Grimme D3(BJ)",
    "ES.Theory.SCF.MemorySize": "6",
    "ES.Theory.CreateCheckpoint": "1",
    "ES.Theory.UseSymmetry": "1",
}
NBO = {"ES.Theory.UseNBO": "1", "ES.Theory.NBOVersion": "Built-in (NBO 3.1)"}
NOSYM = {"ES.Theory.UseSymmetry": "0"}
RAMAN = {"ES.Runtype.Vibration.ComputeRaman": "1"}


def irc(points, step, direction):
    return dict(NOSYM, **{"ES.Runtype.IRC.MaximumStepsValue": points,
                          "ES.Runtype.IRC.StepSizeValue": step,
                          "ES.Runtype.IRC.Direction": direction})


TABLE = {
    "diene-opt-freq": ("GeoVib", []),
    "diene-scan": ("Geometry", [NOSYM]),
    "scan-maximum-freq": ("Vibration", [NOSYM]),
    "diene-s-cis-nbo": ("GeoVib", [NBO, NOSYM]),
    "ethene-nbo": ("GeoVib", [NBO]),
    "reactant-complex": ("GeoVib", []),
    "product": ("GeoVib", []),
    "ts-qst3": ("Transition State (QST)", [NOSYM]),
    "ts-freq": ("Vibration", []),
    "ts-irc": ("IRC", [irc("20", "10", "Both")]),
    "ts-irc-small-steps": ("IRC", [irc("40", "5", "Both")]),
    "ts-irc-reverse": ("IRC", [irc("40", "5", "Reverse")]),
    "hbond-complex": ("GeoVib", [NBO]),
    "hbond-donor": ("GeoVib", [NBO]),
    "hbond-acceptor": ("GeoVib", [NBO]),
    "raman-a": ("GeoVib", [RAMAN]),
    "raman-b": ("GeoVib", [RAMAN]),
}
SCAN = ('<GeomConstraintModel>\n<Constraint type="Torsion">\n<Group>0 1 2 3 </Group>\n'
        '<Value>180 </Value>\n<Scan steps="36" step="10"/>\n</Constraint>\n</GeomConstraintModel>\n')

failures = 0


def check(ok, what):
    global failures
    print(("PASS " if ok else "FAIL ") + what, flush=True)
    failures += not ok


def read(deck):
    """{link0, route, titles, blocks, tail} of a Gaussian input, comparable."""
    lines = [l.split("!")[0].rstrip() for l in deck.splitlines()]
    # The number of processors is set at launch.
    link0 = sorted(l.strip().lower() for l in lines
                   if l.startswith("%") and "nproc" not in l.lower())
    parts = re.split(r"\n\s*\n", "\n".join(l for l in lines if not l.startswith("%")))
    parts = [p for p in parts if p.strip()]
    # 'Opt=() ' is 'Opt', and the order inside the brackets says nothing.
    route = {}
    for m in re.finditer(r"([^\s=()]+)(?:=(\([^)]*\)|[^\s()]+))?", " ".join(parts[0].split())):
        value = (m.group(2) or "").strip("()").lower()
        route[m.group(1).lower()] = sorted(v.strip() for v in value.split(",") if v.strip())
    titles, blocks, tail = [], [], []
    for p in parts[1:]:
        rows = p.strip().split("\n")
        if re.match(r"^-?\d+ +\d+\s*$", rows[0]):
            atoms = [(f[0], tuple(round(float(x), 6) for x in f[1:4]))
                     for f in (r.split() for r in rows[1:])]
            blocks.append((rows[0].split(), atoms))
        elif re.match(r"^[BADX] [\d ]+[SF]\b", rows[0]):
            tail += [" ".join(r.split()) for r in rows]
        else:
            titles.append(p.strip())
    return dict(link0=link0, route=route, titles=titles, blocks=blocks, tail=tail)


def frag(title, atoms):
    return ("# frag\nnum_atoms: %d\ntitle: %s\natom_info: symbol\natom_list:\n" % (len(atoms), title)
            + "".join("%s %.10f %.10f %.10f\n" % ((e,) + c) for e, c in atoms))


def generate(name, runtype, settings, stored):
    work = tempfile.mkdtemp(prefix="ecce-lab-")

    def put(suffix, text):
        with open(os.path.join(work, "w" + suffix), "w") as f:
            f.write(text)
    try:
        shutil.copy(os.path.join(PARSERS, "g16.tpl"), os.path.join(work, "t.tpl"))
        for i, (_, atoms) in enumerate(stored["blocks"]):
            if i == 0:
                put(".frag", frag(name, atoms))
            if len(stored["blocks"]) > 1:
                put(".qst%d.frag" % (i + 1), frag(stored["titles"][i], atoms))
        put(".basis", "useRouteCard 6-31G*\n")
        scan = bool(stored["tail"])
        if scan:
            put(".con", SCAN)
        put(".param", "title: %s\nCategory: DFT\nTheory: RDFT\nRunType: %s\nCharge: 0\n"
                      "ChemSys.Multiplicity: 1\n" % (name, runtype)
            + "".join("%s: %s\n" % kv for kv in settings.items()))
        p = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.gauss16"), "-p", "-f", "-b"]
                           + (["-c"] if scan else []) + ["-n", "w", "-t", "t.tpl"], cwd=work,
                           env=dict(os.environ, ECCE_HOME=ROOT), capture_output=True, text=True)
        if p.returncode:
            return None, p.stdout + p.stderr
        with open(os.path.join(work, "t.tpl")) as f:
            return f.read(), ""
    finally:
        shutil.rmtree(work, ignore_errors=True)


def mdp(text):
    """{key: value}.  The centre atoms of large pull groups and the start time
    are filled in at launch, from the structure and the step before; a pull
    starts its clock at 0."""
    out = {}
    for line in text.splitlines():
        key, eq, value = line.split(";")[0].partition("=")
        if eq:
            out[key.strip().replace("_", "-")] = " ".join(value.split())
    # The PME grid is GROMACS's own choice now (#1527).
    return {k: v for k, v in out.items() if "pbcatom" not in k and not k.startswith("fourier-n") and
            (k != "tinit" or float(out.get("pull-coord1-rate", 0)))}


def md_inputs():
    folder = os.path.join(HERE, "md")
    steps = ("minimise", "equilibrate", "pull", "window-equilibrate", "window-produce")
    for name in steps:
        with open(os.path.join(folder, name + ".xml"), "rb") as f:
            p = subprocess.run([sys.executable, os.path.join(PARSERS, "md.gmxtask")], input=f.read(),
                               env=dict(os.environ, ECCE_HOME=ROOT), capture_output=True)
        with open(os.path.join(folder, name + ".mdp")) as f:
            old = mdp(f.read())
        new = mdp(p.stdout.decode())
        diff = sorted(k for k in set(old) | set(new) if old.get(k) != new.get(k))
        check(p.returncode == 0 and new and not diff, "GROMACS %s: the same run parameters" % name)
        for k in diff:
            print("  %s: stored %s, generated %s" % (k, old.get(k), new.get(k)))


def main():
    files = sorted(f[:-4] for f in os.listdir(STEPS) if f.endswith(".com"))
    check(files == sorted(TABLE), "every stored input has its settings (%d)" % len(files))
    for name, (runtype, parts) in TABLE.items():
        with open(os.path.join(STEPS, name + ".com")) as f:
            old = read(f.read())
        settings = dict(COMMON)
        for p in parts:
            settings.update(p)
        deck, error = generate(name, runtype, settings, old)
        if deck is None:
            check(False, "%s: the generator failed: %s" % (name, error[-300:]))
            continue
        new = read(deck)
        diff = [k for k in ("link0", "route", "blocks", "tail") if new[k] != old[k]]
        check(not diff, "%s: the same calculation as stored" % name)
        for k in diff:
            print("  %s\n    stored    %s\n    generated %s" % (k, str(old[k])[:400], str(new[k])[:400]))
    md_inputs()
    print("%d failure(s)" % failures)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
