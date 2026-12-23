#!/usr/bin/env python3
"""ECCE-PW against Quantum ESPRESSO (pw.x) for the crystals of a first course (#1190).

usage: make_validation.py run ECCE_PW PSEUDODOJO_DIR WORK_DIR OUT.json [--jobs N] [--minutes M] [NAME ...]
       make_validation.py table OUT.json VALIDATION.md

`run` calculates each crystal with both programs, one thread each, N at the same
time: at the measured lattice constant, and with `relax` in the list below also
the cell of lowest energy.  Results are saved after every run; a run not finished
M minutes after the start is stopped and is missing in the file.  `table` writes
the tables between the marks in VALIDATION.md.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
import xml.etree.ElementTree as ET
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

BOHR = 0.529177210903   # angstrom
EV = 27.211386245988    # per hartree
KBAR = 294210.15697     # per hartree/bohr^3
MASS = dict(C=12.011, Si=28.085, Ga=69.723, As=74.922, Mg=24.305, O=15.999, Na=22.990, Cl=35.45, Al=26.982,
            Cu=63.546, Fe=55.845, Ti=47.867)


def fcc(a):
    return [[0, a / 2, a / 2], [a / 2, 0, a / 2], [a / 2, a / 2, 0]]


def bcc(a):
    return [[-a / 2, a / 2, a / 2], [a / 2, -a / 2, a / 2], [a / 2, a / 2, -a / 2]]


def hexagonal(a, c):
    return [[a, 0, 0], [-a / 2, a * 3 ** 0.5 / 2, 0], [0, 0, c]]


def pair(x, y, at):
    return [[x, 0, 0, 0], [y, at, at, at]]


U = 0.305   # oxygen parameter of rutile
RUTILE = [["Ti", 0, 0, 0], ["Ti", .5, .5, .5], ["O", U, U, 0], ["O", 1 - U, 1 - U, 0],
          ["O", .5 + U, .5 - U, .5], ["O", .5 - U, .5 + U, .5]]
GRAPHITE = [["C", 0, 0, .25], ["C", 0, 0, .75], ["C", 1 / 3, 2 / 3, .25], ["C", 2 / 3, 1 / 3, .75]]

# `measured`: lattice constant(s) in angstrom near room temperature, and `gap` in eV: textbook values from
# general knowledge.  Every grid contains Gamma, so that symmetry leaves the same k-points in both programs.
# cutoff in Ry, for the density four times that.
CRYSTALS = {
    "diamond": dict(measured=[3.567], gap="5.5", lattice=fcc(3.567), atoms=pair("C", "C", .25), cutoff=82,
                    grid=[8, 8, 8], bands=8, relax=True),
    "Si": dict(measured=[5.431], gap="1.1", lattice=fcc(5.431), atoms=pair("Si", "Si", .25), cutoff=36,
               grid=[8, 8, 8], bands=8, relax=True),
    "GaAs": dict(measured=[5.653], gap="1.4", lattice=fcc(5.653), atoms=pair("Ga", "As", .25), cutoff=84,
                 grid=[8, 8, 8], bands=18),
    "MgO": dict(measured=[4.212], gap="7.8", lattice=fcc(4.212), atoms=pair("Mg", "O", .5), cutoff=84,
                grid=[6, 6, 6], bands=12, relax=True),
    "NaCl": dict(measured=[5.640], gap="8.5 to 9", lattice=fcc(5.640), atoms=pair("Na", "Cl", .5), cutoff=88,
                 grid=[6, 6, 6], bands=12, relax=True),
    "TiO2 (rutile)": dict(measured=[4.594, 2.959], gap="3.0", lattice=[[4.594, 0, 0], [0, 4.594, 0], [0, 0, 2.959]],
                          atoms=RUTILE, cutoff=84, grid=[4, 4, 6], bands=28),
    "Al": dict(measured=[4.050], lattice=fcc(4.050), atoms=[["Al", 0, 0, 0]], cutoff=40, grid=[12, 12, 12], bands=8,
               metal=True, relax=True),
    "Cu": dict(measured=[3.615], lattice=fcc(3.615), atoms=[["Cu", 0, 0, 0]], cutoff=92, grid=[10, 10, 10], bands=15,
               metal=True, relax=True),
    "Na": dict(measured=[4.291], lattice=bcc(4.291), atoms=[["Na", 0, 0, 0]], cutoff=88, grid=[10, 10, 10], bands=10,
               metal=True),
    "Mg (hcp)": dict(measured=[3.209, 5.211], lattice=hexagonal(3.209, 5.211),
                     atoms=[["Mg", 1 / 3, 2 / 3, .25], ["Mg", 2 / 3, 1 / 3, .75]], cutoff=84, grid=[12, 12, 6], bands=16,
                     metal=True),
    "Fe, no spin": dict(measured=[2.867], lattice=bcc(2.867), atoms=[["Fe", 0, 0, 0]], cutoff=90, grid=[10, 10, 10],
                        bands=14, metal=True),
    "graphite": dict(measured=[2.461, 6.708], lattice=hexagonal(2.461, 6.708), atoms=GRAPHITE, cutoff=82,
                     grid=[9, 9, 3], bands=14, metal=True),
}
WIDTH = 0.02   # Ry, cold smearing


def rows(m):
    return "\n".join(" ".join(f"{x:.10f}" for x in r) for r in m)


def atom_rows(c):
    return "\n".join(a[0] + " " + " ".join(f"{x:.12f}" for x in a[1:]) for a in c["atoms"])


def in_bohr(c):
    return [[x / BOHR for x in r] for r in c["lattice"]]


def qe_input(c, pseudo, relax):
    kinds = list(dict.fromkeys(a[0] for a in c["atoms"]))
    occupations = (f"occupations='smearing', smearing='marzari-vanderbilt', degauss={WIDTH}" if c.get("metal")
                   else "occupations='fixed'")
    return f"""&control
  calculation='{'vc-relax' if relax else 'scf'}', prefix='x', outdir='.', pseudo_dir='{pseudo}', disk_io='low'
  tstress=.true., etot_conv_thr=1e-6, forc_conv_thr=1e-4
/
&system
  ibrav=0, nat={len(c['atoms'])}, ntyp={len(kinds)}, ecutwfc={c['cutoff']}, ecutrho={4 * c['cutoff']}
  {occupations}, nbnd={c['bands']}
/
&electrons
  conv_thr=2e-10, diago_full_acc=.true.
/
{'&ions' + chr(10) + '/' + chr(10) + '&cell' + chr(10) + '  press_conv_thr=0.02' + chr(10) + '/' if relax else ''}
ATOMIC_SPECIES
{chr(10).join(f'{k} {MASS[k]} {k}.upf' for k in kinds)}
CELL_PARAMETERS bohr
{rows(in_bohr(c))}
ATOMIC_POSITIONS crystal
{atom_rows(c)}
K_POINTS automatic
{' '.join(map(str, c['grid']))} 0 0 0
"""


def ecce_input(c, pseudo, relax):
    return f"""functional pbe
pseudo_dir {pseudo}
cutoff {c['cutoff']} ry
kpoints {' '.join(map(str, c['grid']))}
bands {c['bands']}
convergence 1e-10 hartree
stress yes
{f'smearing cold{chr(10)}smearing_width {WIDTH} ry' if c.get('metal') else ''}
{'relax cell' + chr(10) + 'relax_pressure 0.02 kbar' if relax else ''}
lattice bohr
{rows(in_bohr(c))}
end
atoms fractional
{atom_rows(c)}
end
"""


def volume(m):
    (a, b, c), (d, e, f), (g, h, i) = m
    return abs(a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g))


def cubic_constant(c, v):
    """Lattice constant in angstrom of a cubic crystal whose cell has the volume v, bohr^3."""
    return c["measured"][0] * (v / volume(in_bohr(c))) ** (1 / 3)


def numbers(text):
    return [float(x) for x in text.split()]


def read_qe(c, folder, relax):
    out = ET.parse(folder / "x.save" / "data-file-schema.xml").getroot().find("output")
    if relax:
        cell = [numbers(out.find(f"atomic_structure/cell/a{i}").text) for i in (1, 2, 3)]
        if "End of BFGS" not in (folder / "out").read_text():
            raise ValueError("pw.x: not relaxed")
        return dict(a=cubic_constant(c, volume(cell)))
    stress = numbers(out.find("stress").text)
    r = dict(energy=float(out.find("total_energy/etot").text) / len(c["atoms"]),
             pressure=(stress[0] + stress[4] + stress[8]) / 3 * KBAR,
             kpoints=len(out.findall("band_structure/ks_energies")),
             fft=[int(out.find("basis_set/fft_grid").get(f"nr{i}")) for i in (1, 2, 3)])
    if c.get("metal"):
        r["fermi"] = float(out.find("band_structure/fermi_energy").text) * EV
    else:
        filled = round(float(out.find("band_structure/nelec").text)) // 2
        levels = [numbers(k.find("eigenvalues").text) for k in out.findall("band_structure/ks_energies")]
        r["gap"] = (min(e[filled] for e in levels) - max(e[filled - 1] for e in levels)) * EV
    return r


def read_ecce(c, folder, relax):
    text = (folder / "out").read_text()
    find = lambda pattern: float(re.search(pattern, text, re.M).group(1))
    if relax:
        if not re.search(r"^Relaxed in", text, re.M):
            raise ValueError("ecce-pw: not relaxed")
        steps = re.findall(r"Relaxation step +\d+ +(\w+)(.*?)End of step", text, re.S)
        last = [body for state, body in steps if state != "rejected"][-1]
        return dict(a=cubic_constant(c, float(re.search(r"volume +(\S+)", last).group(1))))
    r = dict(energy=find(r"^ +per atom +(\S+)"), pressure=find(r"^Pressure +(\S+) kbar"),
             kpoints=int(find(r"^k-points .* (\d+) calculated")),
             fft=[int(x) for x in re.search(r"^FFT grid +(\d+) x (\d+) x (\d+)", text, re.M).groups()])
    if c.get("metal"):
        r["fermi"] = find(r"^Fermi level +(\S+) eV")
    else:
        r["gap"] = find(r"^Gap at these k +(\S+) eV")
    return r


def calculate(name, program, relax, args, end):
    c = CRYSTALS[name]
    folder = args.work / re.sub(r"\W+", "_", f"{name} {program} {'relax' if relax else 'scf'}")
    folder.mkdir(parents=True, exist_ok=True)
    make, read = (qe_input, read_qe) if program == "qe" else (ecce_input, read_ecce)
    text = make(c, args.pseudo, relax)
    (folder / "in").write_text(text)
    command = ["pw.x", "-i", "in"] if program == "qe" else [str(args.ecce_pw), "--threads", "1", "in"]
    env = dict(os.environ, OMP_NUM_THREADS="1", OPENBLAS_NUM_THREADS="1", TMPDIR=str(args.work))
    left = end - time.monotonic()
    if left < 5:
        raise TimeoutError("no time left")
    start = time.monotonic()
    with open(folder / "out", "w") as o:
        p = subprocess.Popen(command, cwd=folder, env=env, stdin=subprocess.DEVNULL, stdout=o, stderr=subprocess.STDOUT)
        timer = threading.Timer(left, p.kill)
        timer.start()
        _, status, used = os.wait4(p.pid, 0)   # the processor time of this run alone
        p.returncode = os.waitstatus_to_exitcode(status)
        timer.cancel()
    if p.returncode:
        raise RuntimeError(f"{program} ended with status {p.returncode}")
    r = dict(read(c, folder, relax), cpu=round(used.ru_utime + used.ru_stime, 2),
             wall=round(time.monotonic() - start, 2), input=text.replace(str(args.pseudo), "PSEUDODOJO"))
    for f in list(folder.glob("x.save")) + list(folder.glob("x.wfc*")):
        shutil.rmtree(f) if f.is_dir() else f.unlink()
    return r


def run(args):
    end = time.monotonic() + args.minutes * 60
    args.work, args.pseudo, args.ecce_pw = (p.resolve() for p in (args.work, args.pseudo, args.ecce_pw))
    known = json.loads(args.json.read_text()) if args.json.exists() else dict(
        comment="ecce-pw and pw.x 6.7, made by make_validation.py; energy in hartree per atom, gap and fermi in eV, "
                "pressure in kbar, a in angstrom, times in s", crystals={})
    lock = threading.Lock()

    def one(job):
        name, program, relax = job
        what = f"{name}, {program}, {'relax' if relax else 'scf'}"
        try:
            r = calculate(name, program, relax, args, end)
        except Exception as e:
            print(f"FAILED {what}: {e}", flush=True)
            return False
        with lock:
            known["crystals"].setdefault(name, {})[program + ("_relax" if relax else "")] = r
            args.json.write_text(json.dumps(known, indent=1) + "\n")
        print(f"{what}: " + ", ".join(f"{k} {v}" for k, v in r.items() if k != "input"), flush=True)
        return True

    names = args.names or CRYSTALS
    jobs = [(n, p, relax) for relax in (False, True) for n in names for p in ("qe", "ecce")
            if not relax or CRYSTALS[n].get("relax")]
    with ThreadPoolExecutor(args.jobs) as pool:
        good = list(pool.map(one, jobs))
    print(f"DONE {sum(good)} of {len(jobs)}", flush=True)
    return 0 if all(good) else 1


def line(cells):
    return "| " + " | ".join(map(str, cells)) + " |"


def table(args):
    data = json.loads(args.json.read_text())["crystals"]
    both = {n: data[n] for n in CRYSTALS if {"qe", "ecce"} <= data.get(n, {}).keys()}
    out = [line(["crystal", "cutoff, Ry", "k-points", "energy, meV per atom", "gap or Fermi level (F), eV: ECCE-PW", "QE",
                 "difference, meV", "pressure, kbar: ECCE-PW", "QE", "difference", "processor time, s: ECCE-PW", "QE"]),
           "|" + "---|" * 12]
    for n, r in both.items():
        e, q, c = r["ecce"], r["qe"], CRYSTALS[n]
        level, mark = ("fermi", "F ") if c.get("metal") else ("gap", "")
        out.append(line([n, c["cutoff"], "x".join(map(str, c["grid"])), f"{(e['energy'] - q['energy']) * EV * 1000:+.3f}",
                         f"{mark}{e[level]:.4f}", f"{q[level]:.4f}", f"{(e[level] - q[level]) * 1000:+.2f}",
                         f"{e['pressure']:.2f}", f"{q['pressure']:.2f}", f"{e['pressure'] - q['pressure']:+.3f}",
                         f"{e['cpu']:.0f}", f"{q['cpu']:.0f}"]))
    out += ["", line(["crystal", "relaxed a, angstrom: ECCE-PW", "QE", "difference, %", "measured", "ECCE-PW from measured, %",
                      "processor time, s: ECCE-PW", "QE"]), "|" + "---|" * 8]
    for n, c in CRYSTALS.items():
        r = data.get(n, {})
        if {"qe_relax", "ecce_relax"} <= r.keys():
            e, q, m = r["ecce_relax"], r["qe_relax"], c["measured"][0]
            out.append(line([n, f"{e['a']:.4f}", f"{q['a']:.4f}", f"{(e['a'] / q['a'] - 1) * 100:+.3f}", f"{m:.3f}",
                             f"{(e['a'] / m - 1) * 100:+.2f}", f"{e['cpu']:.0f}", f"{q['cpu']:.0f}"]))
    out += ["", line(["crystal", "measured lattice constants, angstrom", "gap, eV: ECCE-PW", "measured"]), "|" + "---|" * 4]
    for n, r in both.items():
        c = CRYSTALS[n]
        out.append(line([n, ", ".join(f"{x:.3f}" for x in c["measured"]),
                         "none" if c.get("metal") else f"{r['ecce']['gap']:.2f}", c.get("gap", "none")]))
    first, last = "<!-- made by tests/pw/make_validation.py -->", "<!-- end of the tables -->"
    text = args.md.read_text()
    before, rest = text.split(first)
    args.md.write_text(before + first + "\n\n" + "\n".join(out) + "\n\n" + last + rest.split(last)[1])
    return 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="action", required=True)
    r = sub.add_parser("run")
    for x in ("ecce_pw", "pseudo", "work", "json"):
        r.add_argument(x, type=Path)
    r.add_argument("names", nargs="*")
    r.add_argument("--jobs", type=int, default=1)
    r.add_argument("--minutes", type=float, default=60)
    t = sub.add_parser("table")
    t.add_argument("json", type=Path)
    t.add_argument("md", type=Path)
    args = p.parse_args()
    return run(args) if args.action == "run" else table(args)


if __name__ == "__main__":
    sys.exit(main())
