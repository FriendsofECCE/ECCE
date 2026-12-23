#!/usr/bin/env python3
"""Makes scf_reference.json: SCF energies and bands of Quantum ESPRESSO (pw.x).

usage: make_scf_reference.py PSEUDODOJO_DIR WORK_DIR OUT.json [CASE ...]

Same pseudopotential files, cutoffs, FFT grid rule and k-points as ecce-pw gets
in run_tests.py; no symmetry, so that both use the same k-points.  The input of
every run is kept in the file.
"""
import json
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


def fcc(a):
    return [[0, a / 2, a / 2], [a / 2, 0, a / 2], [a / 2, a / 2, 0]]


def cubic(a):
    return [[a, 0, 0], [0, a, 0], [0, 0, a]]


DIAMOND = [0, 0, 0], [0.25, 0.25, 0.25]
# lattice in bohr, atoms in fractions, cutoff in Ry (density 4 times that)
CASES = {
    "si_pbe": dict(functional="pbe", lattice=fcc(10.33), atoms=[["Si", *x] for x in DIAMOND],
                   cutoff=36, grid=[4, 4, 4], shift=[0.5, 0.5, 0.5], bands=8),
    "si_lda": dict(functional="lda", lattice=fcc(10.20), atoms=[["Si", *x] for x in DIAMOND],
                   cutoff=32, grid=[4, 4, 4], shift=[0.5, 0.5, 0.5], bands=8),
    "diamond": dict(functional="pbe", lattice=fcc(6.75), atoms=[["C", *x] for x in DIAMOND],
                    cutoff=82, grid=[4, 4, 4], shift=[0, 0, 0], bands=5),
    "nacl": dict(functional="pbe", lattice=fcc(10.75), atoms=[["Na", 0, 0, 0], ["Cl", 0.5, 0.5, 0.5]],
                 cutoff=88, grid=[2, 2, 2], shift=[0, 0, 0], bands=9),
    "mgo": dict(functional="pbe", lattice=fcc(8.03), atoms=[["Mg", 0, 0, 0], ["O", 0.5, 0.5, 0.5]],
                cutoff=84, grid=[2, 2, 2], shift=[0.5, 0.5, 0.5], bands=9),
    # No symmetry at all: phases, signs and off-diagonal metric terms.
    "si_triclinic": dict(functional="pbe", lattice=[[7.1, 0.3, -0.2], [2.9, 6.8, 0.4], [3.3, 2.1, 6.5]],
                         atoms=[["Si", 0.03, 0.01, -0.02], ["Si", 0.29, 0.22, 0.31]],
                         cutoff=24, grid=[2, 2, 2], shift=[0, 0.5, 0], bands=5),
    "si8_pbe": dict(functional="pbe", lattice=cubic(10.33),
                    atoms=[["Si", *(f + s for f in x)] for s in (0, 0.25)
                           for x in ([0, 0, 0], [0, .5, .5], [.5, 0, .5], [.5, .5, 0])],
                    cutoff=24, grid=[2, 2, 2], shift=[0, 0, 0], bands=17),
}
MASS = {"Si": 28.085, "C": 12.011, "Na": 22.990, "Cl": 35.45, "Mg": 24.305, "O": 15.999, "Al": 26.982, "Cu": 63.546}


def qe_input(c, folder):
    # Two bands more for a metal, not stored: pw.x can miss the highest by some meV.
    kinds = list(dict.fromkeys(a[0] for a in c["atoms"]))
    occupations = (f"occupations='smearing', smearing='{c['smearing']}', degauss={c['width']}" if "smearing" in c
                   else "occupations='fixed'")
    rows = lambda m: "\n".join(" ".join(f"{x:.10f}" for x in r) for r in m)
    kind = c.get("relax", "scf")
    limits = ", etot_conv_thr=1e-8, forc_conv_thr=1e-5" if kind != "scf" else ""
    moves = "&ions\n/\n" if kind != "scf" else ""
    if kind == "vc-relax":
        moves += f"&cell\n  press={c.get('pressure', 0)}, press_conv_thr=0.02\n/\n"
    return f"""&control
  calculation='{kind}'{limits}, prefix='x', outdir='.', pseudo_dir='{folder}', verbosity='high'{', tprnfor=.true., tstress=.true.' if c.get('forces') else ''}
/
&system
  ibrav=0, nat={len(c['atoms'])}, ntyp={len(kinds)}, ecutwfc={c['cutoff']}, ecutrho={4 * c['cutoff']}
  {occupations}, nbnd={c['bands'] + (2 if 'smearing' in c else 0)}, nosym=.true.
/
&electrons
  conv_thr=1e-12, diago_full_acc=.true.
/
{moves}ATOMIC_SPECIES
{chr(10).join(f'{k} {MASS[k]} {k}.upf' for k in kinds)}
CELL_PARAMETERS bohr
{rows(c['lattice'])}
ATOMIC_POSITIONS crystal
{chr(10).join(a[0] + ' ' + ' '.join(f'{x:.10f}' for x in a[1:]) for a in c['atoms'])}
K_POINTS automatic
{' '.join(map(str, c['grid']))} {' '.join(str(int(2 * s)) for s in c['shift'])}
"""


def numbers(text):
    return [float(x) for x in text.split()]


def run(name, c, pseudo, work):
    d = work / name
    d.mkdir(parents=True, exist_ok=True)
    text = qe_input(c, pseudo / c["functional"])
    (d / "in").write_text(text)
    with open(d / "in") as i, open(d / "out", "w") as o:
        subprocess.run(["pw.x"], stdin=i, stdout=o, stderr=subprocess.STDOUT, cwd=d, check=True)
    out = ET.parse(d / "x.save" / "data-file-schema.xml").getroot().find("output")
    e = {k.tag: float(k.text) for k in out.find("total_energy")}
    cell = [numbers(out.find(f"atomic_structure/cell/a{i}").text) for i in (1, 2, 3)]
    alat = float(out.find("atomic_structure").get("alat"))
    bands = []
    for k in out.findall("band_structure/ks_energies"):
        cart = numbers(k.find("k_point").text)
        bands.append(dict(k=[round(sum(x * y for x, y in zip(cart, a)) / alat, 8) for a in cell],
                          weight=float(k.find("k_point").get("weight")) / 2,
                          hartree=numbers(k.find("eigenvalues").text)[:c["bands"]]))
    grid = out.find("basis_set/fft_grid")
    metal = "smearing" in c
    if metal:
        level = out.find("band_structure/fermi_energy")
        c = dict(c, fermi=float(level.text)) if level is not None else dict(
            c, fermi=numbers(out.find("band_structure/two_fermi_energies").text))
    if "start" in c:         # with spin; the bands stored are those of spin up
        c = dict(c, moment=float(out.find("magnetization/total").text), absolute=float(out.find("magnetization/absolute").text))
    if c.get("forces"):      # Hartree/bohr per atom, Hartree/bohr^3; a positive pressure has a positive stress
        three = lambda x: [x[i:i + 3] for i in range(0, len(x), 3)]
        c = dict(c, forces=three(numbers(out.find("forces").text)), stress=three(numbers(out.find("stress").text)))
    if "relax" in c:         # the energy is that of the last SCF, for vc-relax with fresh plane waves
        c = dict(c, relaxed_lattice=cell, relaxed_atoms=[numbers(a.text) for a in out.findall("atomic_structure/atomic_positions/atom")])
        if c["relax"] == "vc-relax":
            c["enthalpy"] = float(re.search(r"Final enthalpy\s*=\s*(\S+)", (d / "out").read_text()).group(1)) / 2
    # QE's one-electron term: kinetic, local and nonlocal together.
    return dict(c, qe_input=text.replace(str(pseudo), "PSEUDODOJO"),
                fft=[int(grid.get(f"nr{i}")) for i in (1, 2, 3)],
                waves_density=int(out.find("basis_set/ngm").text),
                energy=dict(total=e["etot"], hartree=e["ehart"], xc=e["etxc"], ewald=e["ewald"],
                            **(dict(smearing=e["demet"]) if metal else {}),
                            one_electron=e["etot"] - e["ehart"] - e["etxc"] - e["ewald"] - (e["demet"] if metal else 0)),
                qe_bands=bands)


def main():
    make(CASES)


def make(cases):
    pseudo, work, target = (Path(a).resolve() for a in sys.argv[1:4])
    known = json.loads(target.read_text()) if target.exists() else {
        "comment": f"pw.x 6.7 (Quantum ESPRESSO), made by {Path(sys.argv[0]).name}; Hartree", "cases": {}}
    for name in sys.argv[4:] or cases:
        known["cases"][name] = run(name, cases[name], pseudo, work)
        print(name, known["cases"][name]["energy"]["total"], flush=True)
    # Lists of numbers on one line each.
    text = re.sub(r'\[\s+([^\[\]{}"]*?)\s+\]', lambda m: "[" + re.sub(r"\s+", " ", m[1]) + "]", json.dumps(known, indent=1))
    target.write_text(text + "\n")


if __name__ == "__main__":
    main()
