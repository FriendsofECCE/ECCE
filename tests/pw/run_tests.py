#!/usr/bin/env python3
"""Tests of the ecce-pw program: run_tests.py ECCE-PW PSEUDO-DIR TEST [CASE ...]"""
import cmath
import glob
import json
import math
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def run(*args):
    return subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)


def files(exe, pseudo):
    """Every bundled file is accepted without a warning; bad calls fail."""
    paths = sorted(glob.glob(os.path.join(pseudo, "*", "*.upf")))
    out = run(exe, "check", *paths)
    print(out.stdout + out.stderr)
    good = len(paths) >= 11 and out.returncode == 0 and out.stdout.count("result             ok") == len(paths)
    good &= run(exe, "check", os.path.join(pseudo, "README.md")).returncode == 1
    good &= run(exe, "check", os.path.join(pseudo, "none.upf")).returncode == 1
    good &= run(exe).returncode == 2
    good &= run(exe, "form", paths[0], "-1").returncode == 1
    return good


def reference(exe, pseudo):
    """The local potential of a crystal on Quantum ESPRESSO's FFT grid
    (pp.x plot_num=2), from this program's form factors by a Fourier sum."""
    good = True
    with open(os.path.join(HERE, "qe_reference.json")) as f:
        cases = json.load(f)["cases"]
    for c in cases:
        alat, atoms = c["alat"], c["atoms"]
        volume = alat ** 3 / 4                      # fcc cells
        tpiba2 = (2 * math.pi / alat) ** 2
        # Reciprocal vectors of ibrav=2 in 2 pi/alat, dual to its a1, a2, a3.
        b = [(-1, -1, 1), (1, 1, 1), (-1, 1, -1)]
        shells = {}
        top = 2 + int(math.sqrt(c["ecutrho"] / tpiba2))
        for h in range(-top, top + 1):
            for k in range(-top, top + 1):
                for l in range(-top, top + 1):
                    g = [h * b[0][x] + k * b[1][x] + l * b[2][x] for x in range(3)]
                    g2 = sum(x * x for x in g)
                    if g2 * tpiba2 <= c["ecutrho"]:
                        s = sum(cmath.exp(-2j * math.pi * sum(g[x] * t[x] for x in range(3))) for t in atoms)
                        shells.setdefault(g2, []).append((h, k, l, s))
        g2s = sorted(shells)
        out = run(exe, "form", os.path.join(pseudo, c["pseudo"]), *["%.17g" % math.sqrt(x * tpiba2) for x in g2s])
        rows = [[float(x) for x in line.split()] for line in out.stdout.splitlines()[1:]]
        v = {g2: 2 * (row[1] + row[2]) / volume for g2, row in zip(g2s, rows)}     # Ry
        mean = v[0] * len(atoms)
        worst = 0.0
        for i, j, k, value in c["points"]:
            n = c["grid"]
            total = sum(v[g2] * (s * cmath.exp(2j * math.pi * (h * i + kk * j + l * k) / n)).real
                        for g2, hs in shells.items() for h, kk, l, s in hs)
            worst = max(worst, abs(total - value))
        print("%s: mean %.9f Ry, QE %.9f; largest difference at %d points %.1e Ry (limit %.0e)"
              % (c["pseudo"], mean, c["mean"], len(c["points"]), worst, c["limit"]))
        good &= worst < c["limit"] and abs(mean - c["mean"]) < c["limit"]
    return good


HARTREE_EV = 27.211386245988


def scf_input(c, pseudo, extra=""):
    """The ecce-pw input of a case of scf_reference.json."""
    rows = lambda m: "\n".join("  " + " ".join(x if isinstance(x, str) else "%.12f" % x for x in r) for r in m)
    if "kpoints" in c:
        points = "kpoint_list\n%s\nend" % rows(c["kpoints"])
    else:
        points = "kpoints %d %d %d shift %g %g %g" % (*c["grid"], *c["shift"])
    return """functional %s
pseudo_dir %s
cutoff %.10g ry
%s
bands %d
convergence 1e-11 hartree
lattice bohr
%s
end
atoms fractional
%s
end
%s
""" % (c["functional"], os.path.join(os.path.abspath(pseudo), c["functional"]), c["cutoff"], points, c["bands"],
       rows(c["lattice"]), rows(c["atoms"]), extra)


def scf(exe, text, *options):
    """Runs an input; energies (Hartree), bands (eV) by k-point, wall time, output."""
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "in")
        with open(path, "w") as f:
            f.write(text)
        out = run(exe, *options, path)
    if out.returncode != 0:
        print(out.stdout + out.stderr)
        raise SystemExit("ecce-pw failed with status %d" % out.returncode)
    r = {"text": out.stdout, "energy": {}, "bands": []}
    for name, value in re.findall(r"^  (\S.*?) +(-?\d+\.\d{10}) +-?\d+\.\d{10}$", out.stdout, re.M):
        r["energy"][name] = float(value)
    r["harris"] = float(re.search(r"Harris-Foulkes\): (\S+)", out.stdout).group(1))
    r["wall"] = float(re.search(r"Wall time (\S+)", out.stdout).group(1))
    r["iterations"] = int(re.search(r"converged in (\d+)", out.stdout).group(1))
    block = out.stdout.split("Band energies")[1].split("Highest filled")[0]
    for part in re.split(r"^k ", block, flags=re.M)[1:]:
        head, _, values = part.partition("\n")
        w = head.split()
        r["bands"].append(([float(x) for x in w[1:4]], float(w[5]), [float(x) for x in values.split()]))
    return r


def same_k(a, b):
    whole = lambda s: all(abs(x - s * y - round(x - s * y)) < 1e-5 for x, y in zip(a, b))
    return whole(1) or whole(-1)


def scf_reference(exe, pseudo, *names):
    """Total energy, its terms and the bands against stored pw.x runs."""
    with open(os.path.join(HERE, "scf_reference.json")) as f:
        cases = json.load(f)["cases"]
    good = True
    for name in names or cases:
        c = cases[name]
        r = scf(exe, scf_input(c, pseudo))
        e, q = r["energy"], c["energy"]
        mine = dict(total=e["TOTAL ENERGY"], hartree=e["Hartree"], xc=e["exchange-correlation"], ewald=e["Ewald"],
                    one_electron=e["kinetic"] + e["local potential"] + e["nonlocal potential"])
        per_atom = 2.0 / len(c["atoms"])                       # Ry per atom
        diff = {k: (mine[k] - q[k]) * per_atom for k in mine}
        worst = 0.0
        for k in c["qe_bands"]:
            match = [b for b in r["bands"] if same_k(b[0], k["k"])]
            if len(match) != 1 or abs(match[0][1] - k["weight"]) > 1e-6:
                print("%s: k-point %s has no partner" % (name, k["k"]))
                return False
            worst = max([worst] + [abs(x - HARTREE_EV * y) for x, y in zip(match[0][2], k["hartree"])])
        fft = [int(x) for x in re.search(r"FFT grid +(\d+) x (\d+) x (\d+)", r["text"]).groups()]
        ok = max(map(abs, diff.values())) < 1e-5 and worst < 1e-3 and fft == c["fft"] and len(r["bands"]) == len(c["qe_bands"])
        ok &= abs(r["harris"] - mine["total"]) < 1e-7
        print("%-13s Ry/atom: " % name + ", ".join("%s %+.1e" % (k, v) for k, v in diff.items())
              + "; bands %.3f meV; %d iterations, %.1f s%s" % (1000 * worst, r["iterations"], r["wall"], "" if ok else "  FAIL"))
        good &= ok
    return good


def reference_case(name, **changes):
    with open(os.path.join(HERE, "scf_reference.json")) as f:
        return dict(json.load(f)["cases"][name], **changes)


def scf_invariance(exe, pseudo):
    """The energy does not depend on what it must not depend on."""
    good = True

    def compare(what, a, b, limit, atoms=2):
        d = 2 * (a - b) / atoms
        ok = abs(d) < limit
        print("%-52s %+.2e Ry/atom (limit %.0e)%s" % (what, d, limit, "" if ok else "  FAIL"))
        return ok

    total = lambda r: r["energy"]["TOTAL ENERGY"]
    si = reference_case("si_pbe", bands=5, cutoff=30)
    base = scf(exe, scf_input(si, pseudo), "--threads", "1")
    four = scf(exe, scf_input(si, pseudo), "--threads", "4")
    good &= compare("Si: 4 threads against 1", total(four), total(base), 1e-9)
    worst = max(abs(x - y) for p, q in zip(base["bands"], four["bands"]) for x, y in zip(p[2][:4], q[2][:4]))
    print("    filled bands differ by %.1e eV" % worst)
    good &= worst < 5e-5
    few = dict(si, grid=[1, 1, 2], shift=[0, 0, 0])            # threads over the bands
    good &= compare("Si, 2 k-points: 4 threads against 1", total(scf(exe, scf_input(few, pseudo), "--threads", "4")),
                    total(scf(exe, scf_input(few, pseudo), "--threads", "1")), 1e-9)
    good &= compare("Si: other mixing", total(scf(exe, scf_input(si, pseudo, "mixing 0.4\nkerker 0.8"))), total(base), 1e-9)

    move = lambda c, by: dict(c, atoms=[[a[0]] + [x + b for x, b in zip(a[1:], by)] for a in c["atoms"]])
    good &= compare("Si: atoms moved by lattice vectors", total(scf(exe, scf_input(move(si, (1, -2, 3)), pseudo))), total(base), 1e-9)
    # Off the grid points the exchange-correlation sum changes (the egg-box error).
    by = (0.0123, 0.0171, 0.0057)
    good &= compare("Si: atoms moved by a third of a grid step", total(scf(exe, scf_input(move(si, by), pseudo))), total(base), 2e-6)
    mgo = reference_case("mgo")
    good &= compare("MgO: atoms moved by a third of a grid step", total(scf(exe, scf_input(move(mgo, by), pseudo))),
                    total(scf(exe, scf_input(mgo, pseudo))), 1e-4)

    # The cubic cell and its k-points folded out into the zone of the 2-atom cell.
    si8 = reference_case("si8_pbe", bands=16)
    points = []
    for i in range(32):
        n = [(i >> d & 1) / 2.0 + (i >> 3 == d + 1) for d in range(3)]
        f = [(n[1] + n[2]) / 2, (n[0] + n[2]) / 2, (n[0] + n[1]) / 2]
        for q in points:
            if same_k(q, f):
                q[3] += 1
                break
        else:
            points.append(f + [1.0])
    prim = reference_case("si_pbe", bands=4, cutoff=si8["cutoff"], kpoints=points)
    small = scf(exe, scf_input(prim, pseudo, "fft_grid 32 32 32"))
    large = scf(exe, scf_input(si8, pseudo, "fft_grid 64 64 64"))
    good &= compare("Si: 8-atom cubic cell against 2 atoms", total(large) / 4, total(small), 1e-8)
    return good


def scf_cutoff(exe, pseudo):
    """More plane waves lower the energy, down to a limit."""
    e = {}
    for ry in (16, 24, 32, 44, 60):
        e[ry] = 1000 * scf(exe, scf_input(reference_case("si_pbe", cutoff=ry, bands=4, grid=[2, 2, 2]), pseudo))["energy"]["TOTAL ENERGY"]
        print("Si, %d Ry: %.4f mRy/atom" % (ry, e[ry]))
    steps = [e[a] - e[b] for a, b in zip(sorted(e), sorted(e)[1:])]
    print("steps " + " ".join("%.3f" % s for s in steps))
    return all(a > b > 0 for a, b in zip(steps, steps[1:])) and steps[-1] < 0.2


def scf_input_errors(exe, pseudo):
    """Wrong input is refused with the reason; a metal and a run that did not converge say so."""
    si = scf_input(reference_case("si_pbe", bands=4, cutoff=16, grid=[2, 2, 2]), pseudo)
    al = scf_input(dict(reference_case("si_pbe", bands=2, cutoff=16, grid=[2, 2, 2]), atoms=[["Al", 0, 0, 0]]), pseudo)
    al2 = scf_input(dict(reference_case("si_pbe", bands=5, cutoff=16, grid=[4, 4, 2], shift=[0, 0, 0]), atoms=[["Al", 0, 0, 0], ["Al", 0.5, 0.5, 0.5]],
                         lattice=[[5.4, 0, 0], [0, 5.4, 0], [0, 0, 7.65]]), pseudo, "max_iterations 100")
    cases = [
        ("no unit", si.replace("cutoff 16 ry", "cutoff 16"), 1, "give the unit"),
        ("unknown keyword", si + "smearing 0.1\n", 1, "unknown keyword 'smearing'"),
        ("open block", si.rsplit("end", 1)[0], 1, "has no 'end'"),
        ("other functional", si.replace("functional pbe", "functional lda"), 1, "another functional"),
        ("flat cell", re.sub(r"lattice bohr.*?end", "lattice bohr\n1 0 0\n0 1 0\n1 1 0\nend", si, flags=re.S), 1, "one plane"),
        ("atoms on each other", re.sub(r"0\.25\d*", "0", si), 1, "same place"),
        ("odd electrons", al, 1, "odd number of electrons"),
        ("too few bands", si.replace("bands 4", "bands 3"), 1, "4 are needed"),
        ("not converged", si + "max_iterations 2\n", 241, "NOT CONVERGED"),
        ("a metal", al2, None, "This is a metal"),
    ]
    good = True
    for name, text, status, message in cases:
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "in")
            with open(path, "w") as f:
                f.write(text)
            out = run(exe, path)
        ok = (status is None or out.returncode == status) and re.search(message, out.stdout + out.stderr) is not None
        print("%-20s status %3d  %s%s" % (name, out.returncode, out.stderr.strip()[:110], "" if ok else "  FAIL"))
        good &= ok
    return good


if __name__ == "__main__":
    tests = {"files": files, "reference": reference, "scf_reference": scf_reference,
             "scf_invariance": scf_invariance, "scf_cutoff": scf_cutoff, "scf_input": scf_input_errors}
    ok = tests[sys.argv[3]](sys.argv[1], sys.argv[2], *sys.argv[4:])
    print("ok" if ok else "FAIL")
    sys.exit(0 if ok else 1)
