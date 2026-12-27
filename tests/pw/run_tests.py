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


def check(ok, what):
    """A call with this name is what tests/guard counts as a check."""
    if not ok:
        print("FAIL: " + what)
    return ok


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
    """The ecce-pw input of a case of scf_reference.json or metals_reference.json."""
    if "smearing" in c:
        extra = "smearing %s\nsmearing_width %g ry\n" % (c["smearing"], c["width"]) + extra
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
    r = {"text": out.stdout, "errors": out.stderr, "energy": {}, "bands": []}
    for name, value in re.findall(r"^  (\S.*?) +(-?\d+\.\d{10}) +-?\d+\.\d{10}$", out.stdout, re.M):
        r["energy"][name] = float(value)
    r["harris"] = float(re.search(r"Harris-Foulkes\): (\S+)", out.stdout).group(1))
    r["wall"] = float(re.search(r"Wall time (\S+)", out.stdout).group(1))
    r["iterations"] = int(re.search(r"converged in (\d+)", out.stdout).group(1))
    block = out.stdout.split("Band energies")[1].split("\nHighest filled")[0].split("\nFermi level")[0].replace("Spin up\n", "").replace("Spin down\n", "")
    for part in re.split(r"^k ", block, flags=re.M)[1:]:
        head, _, values = part.partition("\n")
        w = head.split()
        r["bands"].append(([float(x) for x in w[1:4]], float(w[5]), [float(x) for x in values.split()]))
    return r


def same_k(a, b):
    whole = lambda s: all(abs(x - s * y - round(x - s * y)) < 1e-5 for x, y in zip(a, b))
    return whole(1) or whole(-1)


def fermi(r):
    return float(re.search(r"^Fermi level +(\S+) eV", r["text"], re.M).group(1))


def metals_reference(exe, pseudo, *names):
    """Metals with smearing: as scf_reference, with the smearing term and the Fermi level."""
    return scf_reference(exe, pseudo, *names, file="metals_reference.json")


def scf_reference(exe, pseudo, *names, file="scf_reference.json"):
    """Total energy, its terms and the bands against stored pw.x runs."""
    with open(os.path.join(HERE, file)) as f:
        cases = json.load(f)["cases"]
    good = True
    for name in names or cases:
        c = cases[name]
        r = scf(exe, scf_input(c, pseudo, "symmetry no\n"))   # pw.x had every k-point
        e, q = r["energy"], c["energy"]
        mine = dict(total=e["TOTAL ENERGY"], hartree=e["Hartree"], xc=e["exchange-correlation"], ewald=e["Ewald"],
                    one_electron=e["kinetic"] + e["local potential"] + e["nonlocal potential"])
        if "smearing" in q:
            mine["smearing"] = e["smearing"]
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
        # Cu: pw.x has 0.031091 in the correlation where PBE has 0.0310907, 1.3e-5 Ry here.
        limit = 2.5e-5 if name.startswith("cu") else 1e-5
        ok = max(map(abs, diff.values())) < limit and worst < 1e-3 and fft == c["fft"] and len(r["bands"]) == len(c["qe_bands"])
        ok &= abs(r["harris"] - mine["total"]) < 1e-7
        if "fermi" in c:
            level = 1000 * (fermi(r) - HARTREE_EV * c["fermi"])
            print("%-13s Fermi level %+.3f meV, smearing term %.6f Ry" % (name, level, 2 * e["smearing"]))
            ok &= abs(level) < 1
        print("%-13s Ry/atom: " % name + ", ".join("%s %+.1e" % (k, v) for k, v in diff.items())
              + "; bands %.3f meV; %d iterations, %.1f s%s" % (1000 * worst, r["iterations"], r["wall"], "" if ok else "  FAIL"))
        good &= ok
        with_symmetry = scf(exe, scf_input(c, pseudo))
        good &= compare_symmetry(name, r, with_symmetry, len(c["atoms"]))
    return good


def operations(r):
    """Operations found and used."""
    m = re.search(r"^Symmetry +(\d+) operations(?:, (\d+) used)?", r["text"], re.M)
    return (int(m.group(1)), int(m.group(2) or m.group(1))) if m else (0, 0)


def compare_symmetry(name, no, yes, atoms, count=None, points=None, limit=1e-8):
    """The same crystal with every k-point and with the irreducible ones, Ry per atom;
    forces in Hartree/bohr, stress in kbar, the Fermi level in eV as printed."""
    energy = max(abs(no["energy"][k] - yes["energy"][k]) for k in ("TOTAL ENERGY",)) * 2 / atoms
    found, used = operations(yes)
    text = "%-13s symmetry: %d operations, %d used; %d k-points -> %d; energy %.1e Ry/atom" % (
        name, found, used, len(no["bands"]), len(yes["bands"]), energy)
    ok = energy < limit and abs(sum(b[1] for b in yes["bands"]) - 1) < 1e-6
    ok &= count is None or found == count
    ok &= points is None or (len(no["bands"]), len(yes["bands"])) == points
    if "Fermi level" in no["text"]:
        level = abs(fermi(no) - fermi(yes))
        text += ", Fermi level %.0e eV" % level
        ok &= level < 5e-5
    if "Forces (Hartree/bohr)" in no["text"]:
        worst = max(abs(x - y) for p, q in zip(read_forces(no)[0], read_forces(yes)[0]) for x, y in zip(p, q))
        text += ", forces %.1e" % worst
        ok &= worst < 1e-6
    if "\nStress" in no["text"]:
        worst = max(abs(x - y) for x, y in zip(read_stress(no), read_stress(yes)))
        text += ", stress %.1e kbar" % worst
        ok &= worst < 5e-3
    print(text + ", %.2f s -> %.2f s%s" % (no["wall"], yes["wall"], "" if ok else "  FAIL"))
    return ok


def reference_case(name, file="scf_reference.json", **changes):
    with open(os.path.join(HERE, file)) as f:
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
    return check(all(a > b > 0 for a, b in zip(steps, steps[1:])) and steps[-1] < 0.2,
                 "the energy falls in ever smaller steps, the last below 0.2 mRy")


def scf_input_errors(exe, pseudo):
    """Wrong input is refused with the reason; a metal and a run that did not converge say so."""
    si = scf_input(reference_case("si_pbe", bands=4, cutoff=16, grid=[2, 2, 2]), pseudo)
    al = scf_input(dict(reference_case("si_pbe", bands=2, cutoff=16, grid=[2, 2, 2]), atoms=[["Al", 0, 0, 0]]), pseudo)
    al2 = scf_input(dict(reference_case("si_pbe", bands=5, cutoff=16, grid=[4, 4, 2], shift=[0, 0, 0]), atoms=[["Al", 0, 0, 0], ["Al", 0.5, 0.5, 0.5]],
                         lattice=[[5.4, 0, 0], [0, 5.4, 0], [0, 0, 7.65]]), pseudo, "max_iterations 100")
    cases = [
        ("no unit", si.replace("cutoff 16 ry", "cutoff 16"), 1, "give the unit"),
        ("unknown keyword", si + "smear 0.1\n", 1, "unknown keyword 'smear'"),
        ("open block", si.rsplit("end", 1)[0], 1, "has no 'end'"),
        ("other functional", si.replace("functional pbe", "functional lda"), 1, "another functional"),
        ("dispersion with lda", si.replace("functional pbe", "functional lda\ndispersion d3bj"), 1, "for the functional pbe only"),
        ("unknown dispersion", si + "dispersion d2\n", 1, "must be d3bj or none"),
        ("flat cell", re.sub(r"lattice bohr.*?end", "lattice bohr\n1 0 0\n0 1 0\n1 1 0\nend", si, flags=re.S), 1, "one plane"),
        ("atoms on each other", re.sub(r"0\.25\d*", "0", si), 1, "same place"),
        ("odd electrons", al, 1, "odd number of electrons"),
        ("too few bands", si.replace("bands 4", "bands 3"), 1, "4 are needed"),
        ("not converged", si + "max_iterations 2\n", 241, "NOT CONVERGED"),
        ("a metal", al2, None, "This is a metal(.|\n)*Add 'smearing cold'"),
        ("unknown smearing", si + "smearing 0.1\n", 1, "smearing must be gaussian"),
        ("width alone", si + "smearing_width 0.02 ry\n", 1, "without a smearing"),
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


def metals(exe, pseudo):
    """Smearing: threads, width, mixing of a long cell, a path, and an insulator."""
    good = True

    def check(what, ok):
        nonlocal good
        print("%-86s %s" % (what, "ok" if ok else "FAIL"))
        good &= bool(ok)

    total = lambda r: 2 * r["energy"]["TOTAL ENERGY"]
    zero = lambda r: 2 * r["energy"]["without smearing"]
    al = reference_case("al_cold", file="metals_reference.json", cutoff=20, grid=[4, 4, 4])
    one, four = (scf(exe, scf_input(al, pseudo), "--threads", n) for n in "14")
    check("Al: 4 threads against 1: %+.1e Ry, Fermi level %+.1e eV" % (total(four) - total(one), fermi(four) - fermi(one)),
          abs(total(four) - total(one)) < 1e-9 and abs(fermi(four) - fermi(one)) < 2e-5)

    # Dense enough for the widths below, so that what is left is the smearing.
    dense = dict(al, cutoff=12, grid=[8, 8, 8], bands=6)
    spread = {}
    for kind in ("gaussian", "cold", "methfessel-paxton"):
        r = {w: scf(exe, scf_input(dict(dense, smearing=kind, width=w), pseudo)) for w in (0.05, 0.1)}
        spread[kind] = 1000 * (total(r[0.1]) - total(r[0.05]))
        rest = 1000 * (zero(r[0.1]) - zero(r[0.05]))
        check("Al, %s, width 0.05 to 0.1 Ry: total %+.3f, extrapolated %+.3f mRy" % (kind, spread[kind], rest), abs(rest) < 1)
    check("cold and Methfessel-Paxton change less than Gaussian",
          max(abs(spread["cold"]), abs(spread["methfessel-paxton"])) < 0.2 * abs(spread["gaussian"]))

    # Eight layers, one of them displaced: the long cell in which charge sloshes.
    s, n = 7.63 / math.sqrt(2), 8
    long = dict(al, cutoff=16, lattice=[[s, 0, 0], [0, s, 0], [0, 0, n * 7.63 / 2]], grid=[4, 4, 1], shift=[0.5, 0.5, 0],
                bands=18, atoms=[["Al", (i % 2) / 2, (i % 2) / 2, (i + 0.03 * (i == 1)) / n] for i in range(n)])
    damped, plain = scf(exe, scf_input(long, pseudo)), scf(exe, scf_input(long, pseudo, "kerker 0"))
    check("Al, 8 layers: %d iterations, %d with kerker 0; energies differ by %.1e Ry"
          % (damped["iterations"], plain["iterations"], abs(total(damped) - total(plain))),
          damped["iterations"] < min(14, plain["iterations"]) and abs(total(damped) - total(plain)) < 1e-8)

    path = scf(exe, scf_input(al, pseudo, path_block(L_G_X)))["text"]
    check("a path in Al: bands cross the Fermi level", re.search(r"cross the Fermi level: 2", path) and "band gap" not in path)
    si = reference_case("si_pbe", bands=8, cutoff=16, grid=[2, 2, 2])
    fixed = scf(exe, scf_input(si, pseudo))
    r = scf(exe, scf_input(dict(si, smearing="cold", width=0.002), pseudo, path_block(L_G_X)))
    check("Si with a narrow smearing: energy as with filled bands (%+.1e Ry)" % (total(r) - total(fixed)),
          abs(total(r) - total(fixed)) < 1e-8 and abs(r["energy"]["smearing"]) < 1e-8)
    check("and its path has a gap", "cross the Fermi level: none" in r["text"] and "eV, indirect" in r["text"])
    return good


def read_forces(r):
    """Forces and the net force taken off them, Hartree/bohr."""
    block = r["text"].split("\nForces (Hartree/bohr)\n")[1].split("End of forces")[0]
    net = re.search(r"Net force removed +(\S+) (\S+) (\S+)", r["text"]).groups()
    return [[float(x) for x in line.split()[2:]] for line in block.splitlines()], [float(x) for x in net]


def read_stress(r):
    """The nine components, kbar."""
    block = r["text"].split("\nStress (Hartree/bohr^3")[1].split("End of stress")[0]
    return [float(x) for line in block.splitlines()[1:4] for x in line.split()[-3:]]


def forces(exe, pseudo, *names):
    """Forces against central differences of the total energy, all three directions of the moved atom."""
    from make_forces_reference import CASES
    good = True
    step = 1e-4                                                 # bohr
    for name in names or CASES:
        c = CASES[name]
        moved = 0 if name == "al4_moved" else 1
        r = scf(exe, scf_input(c, pseudo, "forces yes"))
        f, net = read_forces(r)
        time = float(re.search(r"Time for the forces (\S+)", r["text"]).group(1))
        cell = c["lattice"]
        det = lambda m: sum(m[0][i] * (m[1][(i + 1) % 3] * m[2][(i + 2) % 3] - m[1][(i + 2) % 3] * m[2][(i + 1) % 3]) for i in range(3))
        worst = 0.0
        for axis in range(3):
            unit = [step * (i == axis) for i in range(3)]
            change = [det([unit if i == j else cell[i] for i in range(3)]) / det(cell) for j in range(3)]
            e = []
            for sign in (1, -1):
                atoms = [list(a) for a in c["atoms"]]
                atoms[moved][1:] = [x + sign * d for x, d in zip(atoms[moved][1:], change)]
                e.append(scf(exe, scf_input(dict(c, atoms=atoms), pseudo))["energy"]["TOTAL ENERGY"])
            # The energy knows the net force, which the output has taken off.
            got = 2 * (f[moved][axis] + net[axis] / len(f))
            want = -2 * (e[0] - e[1]) / (2 * step)
            print("%-11s %s: force %+.7f, difference of the energy %+.7f Ry/bohr (%+.1e)" % (name, "xyz"[axis], got, want, got - want))
            worst = max(worst, abs(got - want))
        zero = max(abs(sum(x[i] for x in f)) for i in range(3))
        ok = worst < 1e-5 and zero < 1e-8
        print("%-11s net %.1e Ry/bohr; forces %.2f s of %.2f s%s" % (name, 2 * max(map(abs, net)), time, r["wall"], "" if ok else "  FAIL"))
        good &= ok
    return good


def forces_reference(exe, pseudo, *names):
    """Forces against stored pw.x runs, which take off the net force too."""
    stored = os.path.join(HERE, "forces_reference.json")
    if not os.path.exists(stored):
        print("no forces_reference.json: make it with make_forces_reference.py")
        sys.exit(77)
    with open(stored) as f:
        cases = json.load(f)["cases"]
    good = True
    for name in names or cases:
        c = cases[name]
        f = read_forces(scf(exe, scf_input(c, pseudo, "forces yes")))[0]
        worst = 2 * max(abs(x - y) for a, b in zip(f, c["forces"]) for x, y in zip(a, b))
        print("%-11s largest difference from pw.x %.1e Ry/bohr (limit 2e-5)" % (name, worst))
        good &= check(worst < 2e-5, name + ": the forces are those of pw.x")
    return good


def stress_reference(exe, pseudo, *names):
    """The stress against stored pw.x runs, kbar."""
    stored = os.path.join(HERE, "forces_reference.json")
    if not os.path.exists(stored):
        print("no forces_reference.json: make it with make_forces_reference.py")
        sys.exit(77)
    with open(stored) as f:
        cases = json.load(f)["cases"]
    good = True
    for name in names or cases:
        c = cases[name]
        r = scf(exe, scf_input(c, pseudo, "stress yes"))
        block = r["text"].split("\nStress (Hartree/bohr^3")[1].split("End of stress")[0]
        mine = [float(x) for line in block.splitlines()[1:] for x in line.split()[1:4]]
        want = [x for row in c["stress"] for x in row]
        worst = 294210.157 * max(abs(x - y) for x, y in zip(mine, want))
        ok = len(mine) == len(want) == 9 and worst < 0.5
        print("%-11s largest difference from pw.x %.3f kbar (limit 0.5)%s" % (name, worst, "" if ok else "  FAIL"))
        good &= ok
    return good


def read_steps(text):
    """The blocks of a relaxation: number, accepted, energy, largest force, lattice, atoms (fractional), forces."""
    steps = []
    for block in text.split("\nRelaxation step")[1:]:
        lines = block.split("End of step")[0].splitlines()
        number = lambda key: float(re.search(r"^%s +(\S+)" % re.escape(key), block, re.M).group(1))
        at = lines.index("  lattice (bohr)")
        atoms = [line.split() for line in lines[lines.index("  atoms (fractional; force, Hartree/bohr)") + 1:]]
        steps.append(dict(number=int(lines[0].split()[0]), accepted=lines[0].split()[1] == "accepted",
                          energy=number("  energy"), force=number("  largest force"), block=block,
                          lattice=[[float(x) for x in line.split()] for line in lines[at + 1:at + 4]],
                          atoms=[[a[0]] + [float(x) for x in a[1:4]] for a in atoms],
                          forces=[[float(x) for x in a[4:7]] for a in atoms]))
    return steps


def bohr(lattice, difference):
    """Length in bohr of a difference in fractions, the nearest image."""
    d = [x - round(x) for x in difference]
    return sum(sum(f * a[i] for f, a in zip(d, lattice)) ** 2 for i in range(3)) ** 0.5


SI2 = dict(functional="pbe", lattice=[[0, 5.165, 5.165], [5.165, 0, 5.165], [5.165, 5.165, 0]], atoms=[["Si", 0, 0, 0], ["Si", 0.25, 0.25, 0.25]],
           cutoff=24, grid=[2, 2, 2], shift=[0, 0, 0], bands=5)
AL4 = dict(functional="pbe", lattice=[[7.63, 0, 0], [0, 7.63, 0], [0, 0, 7.63]],
           atoms=[["Al", 0, 0, 0], ["Al", 0, .5, .5], ["Al", .5, 0, .5], ["Al", .5, .5, 0]],
           cutoff=20, grid=[3, 3, 3], shift=[0, 0, 0], bands=12, smearing="marzari-vanderbilt", width=0.02)
# With 2 x 2 x 2 k-points the ideal places of Al4 are not even a minimum.
TIGHT = "relax_force 1e-5 hartree/bohr\nrelax_energy 1e-8 hartree\n"


def relax(exe, pseudo):
    """Moved atoms return to the ideal places; symmetric ones and fixed ones stay."""
    good = True

    def check(what, ok):
        nonlocal good
        print("%-86s %s" % (what, "ok" if ok else "FAIL"))
        good &= ok

    for name, c, moved in (("Si2", SI2, [0.27, 0.24, 0.255]), ("Al4", AL4, [0.03, 0.01, -0.02])):
        r = scf(exe, scf_input(c, pseudo, "relax atoms\n" + TIGHT))
        s = read_steps(r["text"])
        off = max(bohr(c["lattice"], [x - y for x, y in zip(a[1:], b[1:])]) for a, b in zip(s[-1]["atoms"], c["atoms"]))
        check("%s, ideal start: %d step, atoms %.1e bohr from it" % (name, len(s), off), len(s) == 1 and off < 1e-8)
        ideal = r["energy"]["TOTAL ENERGY"]
        atoms = [list(a) for a in c["atoms"]]
        atoms[1 if name == "Si2" else 0][1:] = moved
        r = scf(exe, scf_input(dict(c, atoms=atoms), pseudo, "relax atoms\n" + TIGHT))
        s = read_steps(r["text"])
        # Relative to the first atom: nothing holds the crystal as a whole.
        off = max(bohr(c["lattice"], [x - x0 - y + y0 for x, x0, y, y0 in zip(a[1:], s[-1]["atoms"][0][1:], b[1:], c["atoms"][0][1:])])
                  for a, b in zip(s[-1]["atoms"], c["atoms"]))
        cycles = [int(x) for x in re.findall(r"converged in (\d+)", r["text"])] or [0]
        rows = [len(re.findall(r"^ +\d+ +-\d+\.\d{10} ", part, re.M)) for part in r["text"].split("End of step")[:len(s)]]
        check("%s, moved atom: %d steps (SCF iterations %s, %.1f s), atoms %.1e bohr from ideal, energy %+.1e"
              % (name, len(s), " ".join(map(str, rows)), r["wall"], off, r["energy"]["TOTAL ENERGY"] - ideal),
              off < 1e-3 and abs(r["energy"]["TOTAL ENERGY"] - ideal) < 1e-7 and len(s) <= 12 and cycles[0] > 0)
        accepted = [x["energy"] for x in s if x["accepted"]]
        check("%s: accepted steps go down, the last one is the energy printed" % name,
              all(b <= a + 1e-9 for a, b in zip(accepted, accepted[1:])) and abs(accepted[-1] - r["energy"]["TOTAL ENERGY"]) < 1e-9)
        one = scf(exe, scf_input(dict(c, atoms=s[-1]["atoms"]), pseudo))["energy"]["TOTAL ENERGY"]
        check("%s: the last geometry from scratch, energy %+.1e" % (name, one - accepted[-1]), abs(one - accepted[-1]) < 1e-9)

    held = [["Si", 0.01, 0, 0, "fixed"], ["Si", 0.27, 0.24, 0.255]]
    s = read_steps(scf(exe, scf_input(dict(SI2, atoms=held), pseudo, "relax atoms\n" + TIGHT))["text"])
    off = bohr(SI2["lattice"], [x - y - 0.25 for x, y in zip(s[-1]["atoms"][1][1:], held[0][1:4])])
    check("a fixed atom stays, the other goes to it (%.1e bohr)" % off,
          all(x["atoms"][0][1:] == held[0][1:4] for x in s) and "fixed" in s[-1]["block"] and off < 1e-3)

    for what, atoms, extra, status, message in (
            ("too few steps", held, "relax atoms\nrelax_steps 2\n", 241, "NOT RELAXED: the limits were not reached in 2 steps"),
            ("all fixed", [a[:4] + ["fixed"] for a in held], "relax atoms\n", 1, "every atom is fixed"),
            ("force without unit", held, "relax atoms\nrelax_force 1e-3\n", 1, "give the unit: ry/bohr")):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "in")
            with open(path, "w") as f:
                f.write(scf_input(dict(SI2, atoms=atoms), pseudo, extra))
            out = run(exe, path)
        check(what, out.returncode == status and message in out.stdout + out.stderr)
    return good


def relax_cell(exe, pseudo):
    """The relaxed cell of Si and Al against energy-volume curves, a target pressure, a sheared cell."""
    good = True

    def check(what, ok):
        nonlocal good
        print("%-100s %s" % (what, "ok" if ok else "FAIL"))
        good &= ok

    tight = TIGHT + "relax_pressure 0.02 kbar\n"
    fcc = lambda a: [[0, a / 2, a / 2], [a / 2, 0, a / 2], [a / 2, a / 2, 0]]
    volume = lambda m: abs(sum(m[0][i] * (m[1][(i + 1) % 3] * m[2][(i + 2) % 3] - m[1][(i + 2) % 3] * m[2][(i + 1) % 3]) for i in range(3)))
    side = lambda m, cells: (cells * volume(m)) ** (1 / 3)
    si = dict(SI2, cutoff=30)
    al = dict(AL4, atoms=[["Al", 0, 0, 0]], bands=6, cutoff=30, grid=[4, 4, 4])
    found = {}
    for name, c, start, centre in (("Si", si, 10.4, 10.62), ("Al", al, 7.8, 7.65)):
        r = scf(exe, scf_input(dict(c, lattice=fcc(start)), pseudo, "relax cell\n" + tight))
        s = read_steps(r["text"])
        a = found[name] = side(s[-1]["lattice"], 4)
        skew = max(abs(x - y) for p, q in zip(s[-1]["lattice"], fcc(a)) for x, y in zip(p, q))
        check("%s from a = %.2f: %d steps, %.1f s, a = %.4f bohr, off cubic by %.1e" % (name, start, len(s), r["wall"], a, skew),
              len(s) <= 12 and skew < 1e-4 and "Fresh plane waves" in r["text"])
        # Parabola through energies with a new set of waves at each volume but one FFT grid.
        h = 0.15
        e = [scf(exe, scf_input(dict(c, lattice=fcc(centre + d)), pseudo))["energy"]["TOTAL ENERGY"] for d in (-h, -h / 2, 0, h / 2, h)]
        minimum = curve_minimum([-h, -h / 2, 0, h / 2, h], e) + centre
        check("%s: minimum of the energy-volume curve %.4f bohr (%+.2f %%)" % (name, minimum, 100 * (a / minimum - 1)), abs(a / minimum - 1) < 5e-3)

    # The pressure of an energy-volume curve at one set of waves is the stress: V must fall by P/K.
    r = scf(exe, scf_input(dict(si, lattice=fcc(10.5)), pseudo, "relax cell\npressure 5 gpa\n" + tight))
    s = read_steps(r["text"])
    k = 50 / -math.log(volume(s[-1]["lattice"]) * 4 / found["Si"] ** 3)
    check("Si at 50 kbar: a = %.4f bohr, bulk modulus %.0f kbar" % (side(s[-1]["lattice"], 4), k), 800 < k < 1300)

    a = 10.6
    bent = [[0.1, a / 2, a / 2 - 0.15], [a / 2, 0.05, a / 2 + 0.2], [a / 2 + 0.1, a / 2, -0.1]]
    r = scf(exe, scf_input(dict(si, lattice=bent, atoms=[["Si", 0, 0, 0], ["Si", 0.26, 0.24, 0.255]]), pseudo, "relax cell\n" + tight))
    s = read_steps(r["text"])
    m = s[-1]["lattice"]
    lengths = [sum(x * x for x in v) ** 0.5 * 2 ** 0.5 for v in m] + [sum((x - y) ** 2 for x, y in zip(m[i], m[j])) ** 0.5 * 2 ** 0.5 for i, j in ((0, 1), (0, 2), (1, 2))]
    off = bohr(m, [x - y - 0.25 for x, y in zip(s[-1]["atoms"][1][1:], s[-1]["atoms"][0][1:])])
    check("Si sheared, atom moved: %d steps, six edges %.4f to %.4f bohr, atom %.1e off" % (len(s), min(lengths), max(lengths), off),
          max(lengths) - min(lengths) < 0.02 and off < 5e-3 and abs(sum(lengths) / 6 - found["Si"]) < 0.02)
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "in")
        with open(path, "w") as f:
            f.write(scf_input(si, pseudo, "relax atoms\npressure 5 gpa\n"))
        out = run(exe, path)
    check("a pressure at a fixed cell is refused", out.returncode == 1 and "add 'relax cell'" in out.stderr)
    return good


def relax_reference(exe, pseudo, *names):
    """Relaxed atoms and cells against stored pw.x runs."""
    stored = os.path.join(HERE, "relax_reference.json")
    if not os.path.exists(stored):
        print("no relax_reference.json: make it with make_relax_reference.py")
        sys.exit(77)
    with open(stored) as f:
        cases = json.load(f)["cases"]
    good = True
    for name in names or cases:
        c = cases[name]
        cell = c["relax"] == "vc-relax"
        extra = ("relax cell\nrelax_pressure 0.02 kbar\npressure %g kbar\n" % c.get("pressure", 0) if cell else "relax atoms\n") + TIGHT
        r = scf(exe, scf_input(c, pseudo, extra))
        s = read_steps(r["text"])[-1]
        cart = lambda m, a: [sum(f * v[i] for f, v in zip(a[1:], m)) for i in range(3)]
        mine, his = [cart(s["lattice"], a) for a in s["atoms"]], c["relaxed_atoms"]
        dot = lambda a, b: sum(x * y for x, y in zip(a, b))
        minus = lambda a, b: [x - y for x, y in zip(a, b)]

        def shape(lattice, atoms):
            """Lengths of the edges and of the atoms' distances from the first: the same if the crystal is turned."""
            edges = lattice + [minus(lattice[i], lattice[j]) for i, j in ((0, 1), (0, 2), (1, 2))]
            return [dot(v, v) ** 0.5 for v in edges], [dot(v, v) ** 0.5 for v in (minus(a, atoms[0]) for a in atoms[1:])]

        a, b = shape(s["lattice"], mine), shape(c["relaxed_lattice"], his)
        edge, atom = (max([abs(x - y) for x, y in zip(p, q)] or [0]) for p, q in zip(a, b))
        energy = r["energy"]["TOTAL ENERGY"] - c["energy"]["total"]
        text = "%-11s edges %.1e bohr, distances %.1e bohr, energy %+.1e Hartree" % (name, edge, atom, energy)
        ok = len(a[1]) == len(b[1]) and edge < 3e-3 and atom < 3e-3 and abs(energy) < 1e-5
        if cell:
            enthalpy = float(re.search(r"^  enthalpy +(\S+)", s["block"], re.M).group(1)) - c["enthalpy"]
            text += ", enthalpy %+.1e" % enthalpy
            ok &= abs(enthalpy) < 1e-5
        print(text + ("" if ok else "  FAIL"))
        good &= ok
    return good


def curve_minimum(x, y):
    """Of the cubic fitted to the points by least squares."""
    n = 4
    m = [[sum(v ** (i + j) for v in x) for j in range(n)] + [sum(w * v ** i for v, w in zip(x, [q - y[len(y) // 2] for q in y]))] for i in range(n)]
    for i in range(n):
        p = max(range(i, n), key=lambda r: abs(m[r][i]))
        m[i], m[p] = m[p], m[i]
        for r in range(n):
            if r != i:
                f = m[r][i] / m[i][i]
                m[r] = [u - f * v for u, v in zip(m[r], m[i])]
    c = [m[i][n] / m[i][i] for i in range(n)]
    at = 0.0
    for _ in range(50):
        at -= (c[1] + 2 * c[2] * at + 3 * c[3] * at * at) / (2 * c[2] + 6 * c[3] * at)
    return at


def path_block(points):
    return "kpath\n" + "\n".join("  %.10g %.10g %.10g %s %s" % (*p[:4], "" if p[4] is None else p[4]) for p in points) + "\nend"


def read_path(text):
    """The points (distance, k, label, eV) and the summary of a band structure."""
    block, rest = text.split("\nBand structure:")[1].split("End of band structure")
    points = []
    for part in re.split(r"^path ", block, flags=re.M)[1:]:
        head, _, values = part.partition("\n")
        w = head.split()
        points.append((float(w[1]), [float(x) for x in w[2:5]], w[5], [float(x) for x in values.split()]))
    level = lambda name: float(re.search(name + r" +(-?[\d.]+) eV", rest).group(1))
    return points, {n: level(n) for n in ("highest filled level", "lowest empty level", "smallest direct gap", "band gap")}, rest


L_G_X = [[0.5, 0.5, 0.5, "L", 10], [0, 0, 0, "Gamma", 10], [0.5, 0, 0.5, "X", None]]


def bands(exe, pseudo):
    """A path without stored numbers: same bands as the SCF where they share a
    k-point, distances, labels, degeneracies, the gap of Si, and wrong input."""
    si = reference_case("si_pbe", bands=6, cutoff=24, grid=[2, 2, 2], shift=[0, 0, 0])
    # Every point: the one kept of the X star need not be the X of the path.
    r = scf(exe, scf_input(si, pseudo, "symmetry no\n" + path_block(L_G_X)))
    points, gap, rest = read_path(r["text"])
    good = True

    def check(what, ok):
        nonlocal good
        print("%-60s %s" % (what, "ok" if ok else "FAIL"))
        good &= bool(ok)

    check("21 points, 8 bands", len(points) == 21 and all(len(p[3]) == 8 for p in points))
    check("labels", [p[2] for p in points if p[2] != "-"] == ["L", "Gamma", "X"] and points[10][2] == "Gamma")
    a = 10.33
    gamma_l, gamma_x = math.pi * math.sqrt(3) / a, 2 * math.pi / a
    check("distances", abs(points[10][0] - gamma_l) < 2e-6 and abs(points[20][0] - gamma_l - gamma_x) < 2e-6)
    shared = 0
    for k, _, e in r["bands"]:
        for p in points:
            if same_k(k, p[1]):
                shared += 1
                worst = max(abs(x - y) for x, y in zip(e[:4], p[3]))
                check("filled bands at %s as in the SCF (%.1e eV)" % (p[2], worst), worst < 1e-4)
    check("L, Gamma and X are on the grid", shared == 3)
    g = points[10][3]
    check("Gamma: three equal highest filled levels", max(g[1:4]) - min(g[1:4]) < 1e-3)
    top, low = max(p[3][3] for p in points), min(p[3][4] for p in points)
    check("levels and gaps agree with the bands", abs(gap["highest filled level"] - top) < 2e-5
          and abs(gap["lowest empty level"] - low) < 2e-5 and abs(gap["band gap"] - low + top) < 3e-5
          and abs(gap["smallest direct gap"] - min(p[3][4] - p[3][3] for p in points)) < 3e-5)
    check("Si: indirect, from Gamma to a point towards X", "eV, indirect" in rest and points[10][3][3] == top
          and re.search(r"lowest empty level .* at between Gamma and X", rest))
    jump = [[0.5, 0.5, 0.5, "L", 0], [0, 0, 0, "Gamma", 2], [0.5, 0, 0.5, "X", None]]
    points = read_path(scf(exe, scf_input(si, pseudo, path_block(jump) + "\npath_bands 5"))["text"])[0]
    check("a jump", len(points) == 4 and points[0][0] == points[1][0] == 0 and len(points[0][3]) == 5)

    for name, extra, message in (
            ("no steps in the middle", path_block([p[:4] + [None] for p in L_G_X]), "number of steps"),
            ("steps on the last point", path_block([p[:4] + [3] for p in L_G_X]), "last point"),
            ("one point", path_block(L_G_X[-1:]), "two points"),
            ("too few bands", path_block(L_G_X) + "\npath_bands 4", "5 are needed")):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "in")
            with open(path, "w") as f:
                f.write(scf_input(si, pseudo, extra))
            out = run(exe, path)
        check("refused: " + name, out.returncode == 1 and message in out.stderr)
    return good


def bands_reference(exe, pseudo):
    """Si along L-Gamma-X against stored pw.x bands (make_bands_reference.py)."""
    stored = os.path.join(HERE, "bands_reference.json")
    if not os.path.exists(stored):
        print("SKIP: tests/pw/bands_reference.json is not there; make_bands_reference.py makes it with pw.x")
        sys.exit(77)
    with open(stored) as f:
        c = json.load(f)["si_pbe"]
    r = scf(exe, scf_input(c, pseudo, path_block(c["path"]) + "\npath_bands %d" % c["path_bands"]))
    points = read_path(r["text"])[0]
    if len(points) != len(c["path_reference"]):
        print("%d points, pw.x has %d" % (len(points), len(c["path_reference"])))
        return False
    worst = 0.0
    for p, q in zip(points, c["path_reference"]):
        if max(abs(x - y) for x, y in zip(p[1], q["k"])) > 1e-5:
            print("point %s is not pw.x's %s" % (p[1], q["k"]))
            return False
        worst = max([worst] + [abs(x - HARTREE_EV * y) for x, y in zip(p[3], q["hartree"])])
    print("Si, L-Gamma-X, %d points, %d bands: largest difference %.3f meV (limit 1)" % (len(points), c["path_bands"], 1000 * worst))
    return check(worst < 1e-3, "the bands are those of pw.x")


def read_dos(text):
    """Rows (eV, states per eV, states below) and the text after them."""
    block, rest = text.split("\nDensity of states:")[1].split("End of density of states")
    return [[float(x) for x in line.split()] for line in block.split("\n")[2:] if line.strip()], rest


def dos(exe, pseudo):
    """Si: the gap where the bands have it, 8 electrons below; Al against free electrons;
    and wrong input."""
    good = True

    def check(what, ok):
        nonlocal good
        print("%-90s %s" % (what, "ok" if ok else "FAIL"))
        good &= bool(ok)

    si = reference_case("si_pbe", bands=5, cutoff=24, grid=[4, 4, 4], shift=[0.5, 0.5, 0.5])
    r = scf(exe, scf_input(si, pseudo, path_block(L_G_X) + "\ndos yes\ndos_grid 10 10 10\ndos_step 0.02 ev"))
    rows, rest = read_dos(r["text"])
    edges = read_path(r["text"])[1]
    top, bottom = edges["highest filled level"], edges["lowest empty level"]
    gap = [e for e, d, n in rows if abs(d) < 1e-9 and abs(n - 8) < 1e-6]
    check("Si: no states from %.2f to %.2f eV; the bands have the gap from %.2f to %.2f"
          % (gap[0], gap[-1], top, bottom), abs(gap[0] - top) < 0.04 and abs(gap[-1] - bottom) < 0.06)
    below = float(re.search(r"([\d.]+) states below it", rest).group(1))
    # The grid's own edges lie inside the path's edges, by no more than the grids differ.
    edge = re.search(r"highest filled level on this grid +(-?[\d.]+) eV, lowest empty level +(-?[\d.]+) eV, gap +([\d.]+) eV", rest)
    check("Si: grid edges %s, %s eV, gap %s; path %.3f, %.3f" % (edge.group(1), edge.group(2), edge.group(3), top, bottom),
          abs(float(edge.group(1)) - top) < 0.04 and abs(float(edge.group(2)) - bottom) < 0.06
          and abs(float(edge.group(3)) - (float(edge.group(2)) - float(edge.group(1)))) < 1e-4)
    check("Si: %.6f states below the gap" % below, abs(below - 8) < 1e-6)
    summed = sum(d for e, d, n in rows if e < gap[len(gap) // 2]) * 0.02
    check("Si: the density of states sums to %.5f" % summed, abs(summed - 8) < 1e-3)
    check("Si: never negative, the integral never falls", all(d >= 0 for _, d, _ in rows) and all(a[2] <= b[2] for a, b in zip(rows, rows[1:])))

    al = reference_case("al_cold", file="metals_reference.json", cutoff=16, grid=[8, 8, 8])
    r = scf(exe, scf_input(al, pseudo, "dos yes\ndos_grid 16 16 16\ndos_step 0.1 ev"))
    rows, rest = read_dos(r["text"])
    # Free electrons in the same cell: N = V k^3 / 3 pi^2, E = k^2 / 2.
    m = al["lattice"]
    volume = abs(sum(m[0][i] * (m[1][(i + 1) % 3] * m[2][(i + 2) % 3] - m[1][(i + 2) % 3] * m[2][(i + 1) % 3]) for i in range(3)))
    ef = 0.5 * (9 * math.pi ** 2 / volume) ** (2 / 3) * HARTREE_EV
    free = 1.5 * 3 / ef
    at = float(re.search(r"there ([\d.]+) per eV", rest).group(1))
    level = float(re.search(r"on this grid +(-?[\d.]+) eV", rest).group(1))
    below = float(re.search(r"SCF, .*?: ([\d.]+) for 3", rest).group(1))
    check("Al: a metal, so no band edges on the grid", "highest filled level" not in rest)
    check("Al: at the Fermi level %.4f states per eV, free electrons %.4f (ratio %.3f)" % (at, free, at / free), abs(at / free - 1) < 0.15)
    check("Al: %.4f states below the Fermi level of the SCF" % below, abs(below - 3) < 0.03)
    bottom = next(e for e, _, n in rows if n > 0) - 0.05         # half a step
    check("Al: %.2f eV from the lowest level to the Fermi level, free electrons %.2f" % (level - bottom, ef), abs(level - bottom - ef) < 0.6)
    # Below the first Bragg plane the band is a parabola.
    ratio = [n / (3 * ((e - bottom) / ef) ** 1.5) for e, _, n in rows if 3 < e - bottom < 6]
    check("Al: 3 to 6 eV up, states over those of the square root: %.3f to %.3f" % (min(ratio), max(ratio)),
          min(ratio) > 0.9 and max(ratio) < 1.15)

    coarse = dict(si, grid=[2, 2, 2])
    rows, rest = read_dos(scf(exe, scf_input(coarse, pseudo, "dos yes\ndos_width 0.2 ev\ndos_range -3 12 ev\ndos_bands 5"))["text"])
    check("a range from the highest filled level, 15 eV in steps of 0.05", len(rows) == 301 and "bands are missing" in rest)
    for name, extra, message in (("a grid without dos", "dos_grid 4 4 4", "without 'dos yes'"),
                                 ("too few bands", "dos yes\ndos_bands 4", "5 are needed"),
                                 ("a range the wrong way", "dos yes\ndos_range 5 -5 ev", "higher than the first")):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "in")
            with open(path, "w") as f:
                f.write(scf_input(coarse, pseudo, extra))
            out = run(exe, path)
        check("refused: " + name, out.returncode == 1 and message in out.stderr)
    return good


def read_parts(text):
    """Rows of the total by spin, the labels, rows of the parts by spin, states per atom and shell by spin, spilling in %."""
    block, rest = text.split("\nDensity of states:")[1].split("End of density of states")
    number = lambda lines: [[float(x) for x in line.split()] for line in lines if re.match(r" *-?\d", line)]
    head, *parts = re.split(r"^Parts.*\n", block, flags=re.M)
    first, *spins = re.split(r"^Spin (?:up|down):.*\n", head, flags=re.M)
    labels = parts[0].split("\n")[0].split()[1:]
    atoms = re.findall(r"^ +\d+ (\S+) +(.*)$", rest.split("in the orbitals of the atoms")[1].split("spilling")[0], re.M)
    held = [(name, {shell: [float(v) for v in values.split()] for shell, values in re.findall(r"([spdf])((?: +-?\d+\.\d+)+)", line)}) for name, line in atoms]
    return (number(first.split("\n")[2:]), [number(x.split("\n")) for x in spins], labels, [number(x.split("\n")[1:]) for x in parts], held,
            float(re.search(r"no orbital holds\) +(-?[\d.]+) %", rest)[1]))


def dos_parts(exe, pseudo):
    """The density of states by site and shell: the parts and what no orbital holds are the total, symmetry changes nothing."""
    good = True

    def check(what, ok):
        nonlocal good
        print("%-110s %s" % (what, "ok" if ok else "FAIL"))
        good &= bool(ok)

    fcc = lambda a: [[0, a / 2, a / 2], [a / 2, 0, a / 2], [a / 2, a / 2, 0]]
    cold = dict(smearing="cold", width=0.02)
    cases = (
        ("Si", crystal(fcc(10.26), [["Si", 0, 0, 0], ["Si", .25, .25, .25]], 24, 6, (3, 3, 3)), "dos_grid 6 6 6\n"),
        ("MgO", crystal(fcc(7.96), [["Mg", 0, 0, 0], ["O", .5, .5, .5]], 70, 10, (2, 2, 2)), "dos_grid 4 4 4\n"),
        # Two atoms, so that atoms change places; the second orbital set of iron, 3s and 4s, is one shell here.
        ("Fe", crystal([[5.42 if i == j else 0 for j in range(3)] for i in range(3)], [["Fe", 0, 0, 0], ["Fe", .5, .5, .5]], 60, 24, (3, 3, 3), **cold),
         "dos_grid 4 4 4\nspin yes\nstart_moment Fe 3\n"))
    for name, c, extra in cases:
        for method in ("", "dos_width 0.3 ev\n"):
            text = scf_input(c, pseudo, "dos yes\ndos_projected yes\n" + extra + method)
            yes = scf(exe, text)
            total, spins, labels, parts, held, spilled = read_parts(yes["text"])
            lost = float(re.search(r"Time for the parts.* (\S+) s", yes["text"])[1])
            what = name + (", Gaussians" if method else ", tetrahedra")
            whole = spins or [total]
            gap = max(abs(sum(p[1:]) - t[1]) for ts, ps in zip(whole, parts) for t, p in zip(ts, ps))
            check("%s: parts and rest sum to the total within %.6f per eV" % (what, gap), gap < 1e-6 * (len(labels) + 2))
            check("%s: spilling %.3f %%, %.2f s for the parts" % (what, spilled, lost), 0 <= spilled < 2)
            inside = sum(sum(v) for _, shells in held for v in shells.values())
            # Not quite the electrons: another grid than the SCF's, and Gaussians reach into the gap.
            filled = float(re.search(r"SCF, .*?: ([\d.]+) for" if name == "Fe" else r"([\d.]+) states below it", yes["text"])[1])
            check("%s: %.4f of %.4f electrons in the orbitals: %s" % (what, inside, filled, "; ".join(
                n + " " + " ".join("%s %s" % (k, "/".join("%.3f" % x for x in v)) for k, v in shells.items()) for n, shells in held)),
                abs(inside - filled * (1 - spilled / 100)) < 1e-3)
            # The FFT grid can lack the operation that exchanges two atoms.
            alike = name == "MgO" or all(abs(x - y) < 1e-4 for k in held[0][1] for x, y in zip(held[0][1][k], held[1][1][k]))
            check("%s: equal atoms hold the same" % what, alike)
            other = read_parts(scf(exe, text + "symmetry no\n")["text"])
            most = max([abs(x - y) for a, b in zip(parts, other[3]) for p, q in zip(a, b) for x, y in zip(p, q)])
            atoms = max(abs(x - y) for (_, a), (_, b) in zip(held, other[4]) for k in a for x, y in zip(a[k], b[k]))
            peak = max(t[1] for t in total)
            check("%s: without symmetry within %.5f of %.2f per eV, per atom %.5f electrons" % (what, most, peak, atoms),
                  most < 3e-3 * peak and atoms < 1e-3 and len(parts[0]) == len(other[3][0]))
            if name == "MgO":
                shells = dict(held)
                check("MgO: oxygen holds the valence bands", shells["O"]["p"][0] > 4 and shells["Mg"]["p"][0] > 5.8)
            if spins:
                split = max(abs(u[1] + d[1] - t[1]) for t, u, d in zip(total, *spins))
                moment = [v["d"][0] - v["d"][1] for _, v in held]
                fermi = float(re.search(r"Total magnetisation +(\S+)", yes["text"])[1])
                check("Fe: spin up and down are the total within %.6f; d moment %.3f of %.3f per atom" % (split, moment[0], fermi / 2),
                      split < 3e-6 and abs(moment[0] - fermi / 2) < 0.25)
        if name == "Si":
            named = read_parts(scf(exe, text + "dos_sites Si1 Si2\n")["text"])
            check("Si: a column for each named site, the same for both", named[2] == ["Si/Si1/s", "Si/Si1/p", "Si/Si2/s", "Si/Si2/p", "none"]
                  and all(abs(r[1] - r[3]) < 2e-6 and abs(r[2] - r[4]) < 2e-6 for r in named[3][0]))
            plain = scf(exe, text.replace("dos_projected yes\n", ""))["text"]
            check("Si: the total is that of a run without the parts", read_dos(plain)[0] == total and "Parts" not in plain and "spilling" not in plain)
    si = cases[0][1]
    for extra, message in (("dos_projected yes\n", "without 'dos yes'"), ("dos yes\ndos_sites a b\n", "without 'dos_projected yes'"),
                           ("dos yes\ndos_projected yes\ndos_sites a\n", "1 names for 2 atoms")):
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "in"), "w") as f:
                f.write(scf_input(si, pseudo, extra))
            out = run(exe, os.path.join(d, "in"))
        check("refused: " + message, out.returncode != 0 and message in out.stdout + out.stderr)
    # An insulator with spin has two numbers of filled bands.
    o2 = crystal([[10, 0, 0], [0, 9, 0], [0, 0, 9]], [["O", -.115, 0, 0], ["O", .115, 0, 0]], 40, 8, (1, 1, 1))
    held, spilled = read_parts(scf(exe, scf_input(o2, pseudo, "spin yes\ntotal_moment 2\ndos yes\ndos_grid 1 1 1\ndos_projected yes\ndos_width 0.2 ev\n"))["text"])[4:]
    check("O2 with a fixed moment: p of each atom %.3f up, %.3f down, spilling %.2f %%" % (*held[0][1]["p"], spilled),
          abs(held[0][1]["p"][0] - held[0][1]["p"][1] - 1) < 0.1 and spilled < 3)
    # Four unpaired electrons: a filled level of spin up lies above an empty one of spin down, each spin has its own gap.
    text = scf(exe, scf_input(o2, pseudo, "spin yes\ntotal_moment 4\ndos yes\ndos_grid 1 1 1\ndos_projected yes\ndos_width 0.05 ev\n"))["text"]
    held, spilled = read_parts(text)[4:]
    both = [sum(v[s] for _, shells in held for v in shells.values()) for s in (0, 1)]
    check("O2 with four unpaired electrons: %.3f up and %.3f down in the orbitals, spilling %.2f %%" % (*both, spilled),
          # The eighth level is a diffuse one, which the orbitals of the atoms hold in part only.
          both[0] > 6.5 and abs(both[1] - 4) < 0.1 and abs(sum(both) - 12 * (1 - spilled / 100)) < 1e-3)
    return good


def dos_electrons(exe, pseudo):
    """The integral of each spin up to its Fermi level on the grid is its number of electrons."""
    good = True
    cold = dict(smearing="cold", width=0.02)
    iron = crystal(BCC(5.42), [["Fe", 0, 0, 0]], 60, 14, (4, 4, 4), **cold)
    cases = (("Al", crystal(FCC(7.63), [["Al", 0, 0, 0]], 20, 8, (4, 4, 4), **cold), "", [3]),
             ("Si", crystal(FCC(10.26), [["Si", 0, 0, 0], ["Si", .25, .25, .25]], 20, 6, (3, 3, 3)), "", [8]),
             ("Fe, free moment", iron, "spin yes\nstart_moment Fe 3\n", [16]),
             ("Fe, moment 1.5", iron, "spin yes\ntotal_moment 1.5\n", [8.75, 7.25]))
    for name, c, extra, wanted in cases:
        for method in ("", "dos_width 0.1 ev\n"):
            text = scf(exe, scf_input(c, pseudo, extra + "dos yes\ndos_projected yes\ndos_grid 6 6 6\ndos_step 0.01 ev\n" + method))["text"]
            total, spins, _, parts, held, spilled = read_parts(text)
            line = re.search(r"Fermi levels? on this grid +(\S+) eV(?: \(up\), (\S+) eV)?", text)
            gap = re.search(r"highest filled level on this grid (\S+) eV, lowest empty level (\S+) eV", text)
            levels = [0.5 * (float(gap[1]) + float(gap[2]))] if gap else [float(x) for x in line.groups() if x]
            found = []
            for level, rows in zip(levels, spins if len(wanted) == 2 else [total]):
                above = next(i for i, r in enumerate(rows) if r[0] > level)
                (a, _, n), (b, _, m) = rows[above - 1:above + 1]
                found.append(n + (m - n) * (level - a) / (b - a))
            ok = len(found) == len(wanted) and all(abs(x - y) < 0.01 for x, y in zip(found, wanted))
            if spins:
                ok = ok and all(abs(u[2] + d[2] - t[2]) < 3e-6 for t, u, d in zip(total, *spins))
            print("%-90s %s" % ("%s, %s: %s of %s electrons below the Fermi level, spilling %.2f %%" % (name, "Gaussians" if method else "tetrahedra",
                  " and ".join("%.4f" % x for x in found), " and ".join("%g" % x for x in wanted), spilled), "ok" if ok else "FAIL"))
            good &= ok
    return good


def dos_reference(exe, pseudo):
    """Si and Al against dos.x of Quantum ESPRESSO (make_dos_reference.py)."""
    stored = os.path.join(HERE, "dos_reference.json")
    if not os.path.exists(stored):
        print("SKIP: tests/pw/dos_reference.json is not there; make_dos_reference.py makes it with pw.x and dos.x")
        sys.exit(77)
    with open(stored) as f:
        cases = json.load(f)["cases"]
    good = True
    for name, c in cases.items():
        text = scf(exe, scf_input(c, pseudo, c["dos_input"]))["text"]
        mine = {round(e, 2): (d, n) for e, d, n in read_dos(text)[0]}
        for method, limits in (("gaussian", (0.02, 0.01)), ("tetrahedra", (None, 0.03))):
            if method == "tetrahedra":
                mine = {round(e, 2): (d, n) for e, d, n in read_dos(scf(exe, scf_input(c, pseudo, re.sub(r"dos_width.*\n", "", c["dos_input"])))["text"])[0]}
            common = [(q, mine[round(q[0], 2)]) for q in c[method] if round(q[0], 2) in mine]
            # dos.x sums its values up to and with this energy: half a step further than ours
            worst = [max(abs(q[1] - m[0]) for q, m in common), max(abs(q[2] - m[1] - 0.005 * q[1]) for q, m in common)]
            ok = len(common) > 500 and worst[1] < limits[1] and (limits[0] is None or worst[0] < limits[0])
            print("%s, %s, %d energies: DOS within %.4f per eV%s, integral within %.4f (limit %g)%s"
                  % (name, method, len(common), worst[0], " (limit %g)" % limits[0] if limits[0] else "", worst[1], limits[1], "" if ok else "  FAIL"))
            good &= ok
    return good


FCC = lambda a: [[0, a / 2, a / 2], [a / 2, 0, a / 2], [a / 2, a / 2, 0]]
BCC = lambda a: [[-a / 2, a / 2, a / 2], [a / 2, -a / 2, a / 2], [a / 2, a / 2, -a / 2]]
HEX = lambda a, c: [[a, 0, 0], [-a / 2, a * 3 ** 0.5 / 2, 0], [0, 0, c]]


def crystal(lattice, atoms, cutoff, bands, grid, shift=(0, 0, 0), functional="pbe", **more):
    return dict(lattice=lattice, atoms=atoms, cutoff=cutoff, bands=bands, grid=grid, shift=shift, functional=functional, **more)


def symmetry_cases():
    """Crystal, operations found, k-points without and with symmetry (None = not looked at)."""
    si = [["Si", 0, 0, 0], ["Si", 0.25, 0.25, 0.25]]
    cold = dict(smearing="cold", width=0.02)
    cube = [[7.65 if i == j else 0 for j in range(3)] for i in range(3)]
    al4 = [["Al", 0, 0, 0], ["Al", 0, 0.5, 0.5], ["Al", 0.5, 0, 0.5], ["Al", 0.5, 0.5, 0]]
    third = 1 / 3
    return {
        "Si": (crystal(FCC(10.26), si, 24, 5, (4, 4, 4)), 48, (36, 8)),
        "Si, shifted": (crystal(FCC(10.26), si, 24, 5, (4, 4, 4), (0.5, 0.5, 0.5)), 48, (32, 10)),
        # half a step along one axis only: the grid has less symmetry than the crystal
        "Si, one shift": (crystal(FCC(10.26), si, 24, 5, (4, 4, 4), (0.5, 0, 0)), 48, None),
        # the grid of 24 holds the translation by a quarter, that of 27 does not
        "Si, FFT 24": (crystal(FCC(10.26), si, 24, 5, (4, 4, 4)), 48, (36, 8), "fft_grid 24 24 24\n"),
        # [111] stays a threefold axis: 3 rotations and 3 mirrors, twice with the exchange of the atoms
        "Si, along 111": (crystal(FCC(10.26), [si[0], ["Si", 0.26, 0.26, 0.26]], 24, 5, (3, 3, 3)), 12, None),
        # no rotation stays, only the inversion that exchanges the atoms
        "Si, displaced": (crystal(FCC(10.26), [si[0], ["Si", 0.27, 0.24, 0.255]], 24, 5, (3, 3, 3)), 2, (14, 14)),
        "NaCl": (crystal(FCC(10.66), [["Na", 0, 0, 0], ["Cl", 0.5, 0.5, 0.5]], 60, 9, (3, 3, 3)), 48, (14, 4)),
        "Al": (crystal(FCC(7.65), [["Al", 0, 0, 0]], 20, 6, (8, 8, 8), **cold), 48, (260, 29)),
        "Al4": (crystal(cube, al4, 20, 14, (4, 4, 4), **cold), 192, (36, 10)),
        "Fe": (crystal(BCC(5.2), [["Fe", 0, 0, 0]], 60, 14, (4, 4, 4), **cold), 48, (36, 8)),
        "graphene": (crystal(HEX(4.65, 14.0), [["C", third, 2 * third, 0.25], ["C", 2 * third, third, 0.25]], 40, 8, (6, 6, 1), **cold),
                     24, (20, 7)),
        "graphite": (crystal(HEX(4.65, 12.68), [["C", 0, 0, 0.25], ["C", 0, 0, 0.75], ["C", third, 2 * third, 0.25],
                                                ["C", 2 * third, third, 0.75]], 40, 13, (4, 4, 2), **cold), 24, (20, 8)),
    }


def symmetry(exe, pseudo, *names):
    """Energy, forces, stress and Fermi level with every k-point and with the irreducible ones."""
    good = True
    for name, (c, count, points, *extra) in symmetry_cases().items():
        if names and name not in names:
            continue
        extra = "forces yes\nstress yes\n" + "".join(extra)
        # Levels and stress are first order in the error of the density, the energy second.
        text = scf_input(c, pseudo, extra).replace("convergence 1e-11", "convergence 1e-12")
        no, yes = scf(exe, text + "symmetry no\n"), scf(exe, text)
        good &= compare_symmetry(name, no, yes, len(c["atoms"]), count, points)
    return good


def symmetry_dos_relax(exe, pseudo):
    """The density of states and a relaxation with and without symmetry."""
    good = True
    cases = symmetry_cases()
    for name, grid, points in (("Si", 10, (504, 47)), ("Al", 12, (868, 72)), ("graphite", 8, None)):
        c = dict(cases[name][0], grid=(3, 3, 3))
        for method in ("", "dos_width 0.2 ev\n"):
            text = scf_input(c, pseudo, "dos yes\ndos_grid %d %d %d\n" % (grid, grid, grid if name != "graphite" else 2) + method)
            no, yes = scf(exe, text + "symmetry no\n"), scf(exe, text)
            count = [int(re.search(r"k-points \((\d+) calculated\)", r["text"]).group(1)) for r in (no, yes)]
            a, b = read_dos(no["text"])[0], read_dos(yes["text"])[0]
            # An edge of a band moves by the last digit of a level; the integral is what counts.
            worst = max(abs(p[2] - q[2]) for p, q in zip(a, b))
            ok = len(a) == len(b) and worst < 2e-3 and (points is None or tuple(count) == points)
            print("%-9s DOS, %s: %d k-points -> %d, integral within %.1e, %.2f s -> %.2f s%s" % (
                name, "Gaussian" if method else "tetrahedra", *count, worst, no["wall"], yes["wall"], "" if ok else "  FAIL"))
            good &= ok

    si8 = [["Si", *x] for x in ((0, 0, 0), (0, .5, .5), (.5, 0, .5), (.5, .5, 0), (.25, .25, .25), (.25, .75, .75), (.75, .25, .75), (.75, .75, .25))]
    along = cases["Si, along 111"][0]
    for name, c, extra, count in (
            ("Si, along 111", along, "relax atoms\n", 12),
            ("Si, along 111, cell", along, "relax cell\n", 12),
            # one atom held: only what leaves it in its place stays
            ("Si, one fixed", dict(along, atoms=[along["atoms"][0] + ["fixed"], along["atoms"][1]]), "relax atoms\n", 6),
            ("Si8, cell", crystal([[10.0 if i == j else 0 for j in range(3)] for i in range(3)], si8, 16, 17, (2, 2, 2)), "relax cell\n", 192)):
        text = scf_input(c, pseudo, extra)
        no, yes = scf(exe, text + "symmetry no\n"), scf(exe, text)
        found = operations(yes)[0]
        energy = abs(no["energy"]["TOTAL ENERGY"] - yes["energy"]["TOTAL ENERGY"]) * 2 / len(c["atoms"])
        steps = [len(read_steps(r["text"])) for r in (no, yes)]
        ok = found == count and energy < 1e-7
        print("relax %-19s %d operations, %d -> %d steps, energy %.1e Ry/atom, %.2f s -> %.2f s%s" % (
            name, found, *steps, energy, no["wall"], yes["wall"], "" if ok else "  FAIL"))
        good &= ok
    return good


def spin_run(exe, c, pseudo, extra):
    r = scf(exe, scf_input(c, pseudo, extra))
    for word in ("Total", "Absolute"):
        found = re.search(word + r" magnetisation +(\S+)", r["text"])
        r[word] = float(found.group(1)) if found else 0.0
    return r


def spin(exe, pseudo):
    """Iron and O2 are magnetic and lower in energy than without spin; Al and Si are not; forces against differences."""
    cold = dict(smearing="cold", width=0.02)
    fe = crystal([[-2.71, 2.71, 2.71], [2.71, -2.71, 2.71], [2.71, 2.71, -2.71]], [["Fe", 0, 0, 0]], 80, 12, (8, 8, 8), (.5, .5, .5), **cold)
    al = crystal([[0, 3.825, 3.825], [3.825, 0, 3.825], [3.825, 3.825, 0]], [["Al", 0, 0, 0]], 30, 6, (6, 6, 6), **cold)
    si = crystal([[0, 5.165, 5.165], [5.165, 0, 5.165], [5.165, 5.165, 0]], [["Si", 0, 0, 0], ["Si", .26, .25, .24]], 30, 5, (2, 2, 2), (.5, .5, .5))
    o2 = lambda x: crystal([[10, 0, 0], [0, 9, 0], [0, 0, 9]], [["O", -.115, 0, 0], ["O", x, 0, 0]], 60, 8, (1, 1, 1))
    good = True
    for name, c, extra, moment, lower in (("Fe", fe, "start_moment Fe 3\n", 2.2, True), ("O2", o2(.125), "total_moment 2\n", 2, True),
                                          ("Al", al, "", 0, False), ("Si", si, "total_moment 0\n", 0, False)):
        no, yes = spin_run(exe, c, pseudo, ""), spin_run(exe, c, pseudo, "spin yes\n" + extra)
        gain = no["energy"]["TOTAL ENERGY"] - yes["energy"]["TOTAL ENERGY"]
        ok = abs(yes["Total"] - moment) < (0.05 if name == "Fe" else 1e-3) and (gain > 0.01 if lower else abs(gain) < 1e-8)
        ok &= abs(yes["harris"] - yes["energy"]["TOTAL ENERGY"]) < 1e-7
        print("%-3s moment %.4f, absolute %.4f, %.8f Hartree below the run without spin, %.2f s -> %.2f s%s" % (
            name, yes["Total"], yes["Absolute"], gain, no["wall"], yes["wall"], "" if ok else "  FAIL"))
        good &= ok
    extra = "spin yes\ntotal_moment 2\nforces yes\n"
    low, here, high = (spin_run(exe, o2(.125 + d), pseudo, extra) for d in (-1e-3, 0, 1e-3))
    want = -(high["energy"]["TOTAL ENERGY"] - low["energy"]["TOTAL ENERGY"]) / 0.02
    got = float(re.search(r"^ +2 O +(\S+)", here["text"], re.M).group(1))
    ok = abs(got - want) < 3e-5
    print("O2 force %.7f, difference of the energy %.7f Hartree/bohr%s" % (got, want, "" if ok else "  FAIL"))
    return good and ok


def spin_reference(exe, pseudo, *names):
    """Energies, moments and Fermi levels against pw.x with nspin=2."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "spin_reference.json")
    if not os.path.exists(path):
        print("no spin_reference.json: make it with make_spin_reference.py")
        sys.exit(77)
    good = True
    for name, c in json.load(open(path))["cases"].items():
        if names and name not in names:
            continue
        extra = "spin yes\n" + "".join("start_moment %s %g\n" % m for m in c["start"].items())
        if "total" in c:
            extra += "total_moment %g\n" % c["total"]
        r = spin_run(exe, c, pseudo, extra)
        energy = (r["energy"]["TOTAL ENERGY"] - c["energy"]["total"]) * 2 / len(c["atoms"])
        moment, size = r["Total"] - c["moment"], r["Absolute"] - c["absolute"]
        ok = abs(energy) < 1e-4 and max(abs(moment), abs(size)) < 0.01
        print("%-9s energy %+.1e Ry/atom, moment %+.4f, absolute %+.4f%s" % (name, energy, moment, size, "" if ok else "  FAIL"))
        good &= ok
    return good


def read_vibrations(text):
    """Frequencies (cm-1), modes [mode][atom][xyz], the translations before the sum rule."""
    block = text.split("\nVibrations (cm-1)")[1].split("End of vibrations")[0]
    modes = [[[float(x) for x in l.split()[2:5]] for l in part.splitlines()[1:]] for part in block.split("\nMode ")[1:]]
    rule = re.search(r"translations had (\S+), (\S+), (\S+) cm-1", text).groups()
    return [float(x) for x in re.findall(r"^Mode +\d+ +(\S+)", block, re.M)], modes, [float(x) for x in rule]


def vibrations(exe, pseudo):
    """Against the curvature of the energy along a mode, and with symmetry against without; the error of the grid."""
    good = True
    third = 1 / 3
    cases = {"Si": (crystal(FCC(10.26), [["Si", 0, 0, 0], ["Si", 0.25, 0.25, 0.25]], 20, 5, (3, 3, 3)), 28.0855, 28.0855),
             # one layer: the modes along the axis differ from those across it
             "SiC layer": (crystal([[5.85, 0, 0], [-2.925, 5.85 * 0.75 ** 0.5, 0], [0, 0, 10]],
                                   [["Si", third, 2 * third, 0.5], ["C", 2 * third, third, 0.5]], 30, 5, (2, 2, 1)), 28.0855, 12.0107),
             # spin, and a translation of half the cell; the H point of bcc iron
             "Fe, spin": (crystal([[5.36 if i == j else 0 for j in range(3)] for i in range(3)], [["Fe", 0, 0, 0], ["Fe", 0.5, 0.5, 0.5]], 40, 24,
                                  (2, 2, 2), (0.5, 0.5, 0.5), smearing="gaussian", width=0.02), 55.845, 55.845)}
    for name, (c, m1, m2) in cases.items():
        spin = "spin yes\nstart_moment Fe 3\n" if "spin" in name else ""
        w, modes, rule = read_vibrations(scf(exe, scf_input(c, pseudo, spin + "vibrations yes\n"))["text"])
        apart, found = 0, 12
        if not spin:   # iron without symmetry takes 20 s; pw_vibration_unit has its orbitals
            r = scf(exe, scf_input(c, pseudo, "vibrations yes\nsymmetry no\n"))
            apart = max(abs(a - b) for a, b in zip(w, read_vibrations(r["text"])[0]))
            found = int(re.search(r"(\d+) displaced structures", r["text"]).group(1))
        # The highest mode: the atoms against each other along its own direction. The energy has the error of the grid,
        # the frequencies do not: the cutoffs are high enough for the two to agree.
        d = modes[-1]
        size = 0.02
        cell = c["lattice"]
        det = lambda m: sum(m[0][i] * (m[1][(i + 1) % 3] * m[2][(i + 2) % 3] - m[1][(i + 2) % 3] * m[2][(i + 1) % 3]) for i in range(3))
        e = []
        for sign in (-1, 0, 1):
            atoms = [list(a) for a in c["atoms"]]
            for a, u in zip(atoms, d):
                for j in range(3):
                    a[1 + j] += sign * size * det([u if i == j else cell[i] for i in range(3)]) / det(cell)
            e.append(scf(exe, scf_input(dict(c, atoms=atoms), pseudo, spin))["energy"]["TOTAL ENERGY"])
        mass = 1822.888486209 * sum(m * sum(x * x for x in u) for m, u in zip((m1, m2), d))
        curved = ((e[0] - 2 * e[1] + e[2]) / size ** 2 / mass) ** 0.5 * 219474.6313632
        ok = apart < 0.2 and abs(curved - w[-1]) < 1.5 and found == 12 and w[:3] == [0, 0, 0]
        print("%-9s %s cm-1; without symmetry %s; from the energy %.2f; sum rule %.2f%s" % (
            name, " ".join("%.2f" % x for x in w[3:]), "not run" if spin else "%.3f apart" % apart, curved, max(map(abs, rule)), "" if ok else "  FAIL"))
        good &= ok
    # The grid of the exchange-correlation energy holds the atoms back; the sum rule must take that out.
    salt = crystal(FCC(10.66), [["Na", 0, 0, 0], ["Cl", 0.5, 0.5, 0.5]], 50, 9, (2, 2, 2))
    coarse, fine = (read_vibrations(scf(exe, scf_input(salt, pseudo, "vibrations yes\n" + grid))["text"]) for grid in ("", "fft_grid 54 54 54\n"))
    good &= check(abs(coarse[0][3] - fine[0][3]) < 2 and coarse[2][0] > 40, "NaCl: %.2f cm-1, on a finer grid %.2f; sum rule %.2f and %.2f" % (
        coarse[0][3], fine[0][3], coarse[2][0], fine[2][0]))
    # A molecule in vacuum: its rotations are given as 0 and named. H2 (linear) and H3+ (charged, across the border of the cell).
    side = 1.65
    for name, places, electrons, extra, turns in (
            ("H2", [[0, 0, -0.71], [0, 0, 0.71]], 2, "", 2),
            ("H3+", [[-0.4, 0, 0], [side - 0.4, 0, 0], [side / 2 - 0.4, side * 0.75 ** 0.5, 0]], 2, "charge 1\n", 3)):
        c = crystal([[11.5 if i == j else 0 for j in range(3)] for i in range(3)], [["H"] + [x / 11.5 for x in p] for p in places], 20, electrons, (1, 1, 1))
        text = scf(exe, scf_input(c, pseudo, extra + "vibrations yes\n"))["text"]
        w = read_vibrations(text)[0]
        lead = 3 + turns
        good &= check(w[:lead] == [0] * lead and min(w[lead:]) > 2000 and len(re.findall(r"^Mode.*  rotation$", text, re.M)) == turns
                      and "its rotations are not vibrations" in text, name + ": %d rotations, then %s cm-1" % (turns, " ".join("%.1f" % x for x in w[lead:])))
    return good


def charge(exe, pseudo):
    """Forces of a charged cell against the energy; H3+ in two boxes with the first Makov-Payne term; what is refused."""
    good, side = True, 1.65
    def ion(box, push=0.0, extra=""):
        places = [[push, 0, 0], [side, 0, 0], [side / 2, side * 0.75 ** 0.5, 0]]
        c = crystal([[box if i == j else 0 for j in range(3)] for i in range(3)], [["H"] + [x / box for x in p] for p in places], 30, 2, (1, 1, 1))
        return scf(exe, scf_input(c, pseudo, "charge 1\n" + extra))
    f, net = read_forces(ion(10, 0.05, "forces yes\n"))
    step = 1e-3
    want = -(ion(10, 0.05 + step)["energy"]["TOTAL ENERGY"] - ion(10, 0.05 - step)["energy"]["TOTAL ENERGY"]) / (2 * step)
    got = f[0][0] + net[0] / 3
    good &= check(abs(got - want) < 2e-5, "H3+: force %+.7f, difference of the energy %+.7f Hartree/bohr" % (got, want))
    raw, corrected = [], []
    for box in (12, 18):
        r = ion(box)
        raw.append(r["energy"]["TOTAL ENERGY"])
        corrected.append(raw[-1] + float(re.search(r"add about (\S+) Hartree", r["text"]).group(1)))
    good &= check(abs(corrected[1] - corrected[0]) < 0.1 * abs(raw[1] - raw[0]),
                  "H3+: boxes of 12 and 18 bohr differ by %.5f Hartree, with the correction by %.5f" % (raw[1] - raw[0], corrected[1] - corrected[0]))
    c = crystal(FCC(10.26), [["Si", 0, 0, 0], ["Si", 0.25, 0.25, 0.25]], 20, 5, (2, 2, 2))
    for extra in ("stress yes\n", "relax cell\n"):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "in")
            with open(path, "w") as out:
                out.write(scf_input(c, pseudo, "charge 2\n" + extra))
            bad = run(exe, path)
        good &= check(bad.returncode == 1 and "uniform background" in bad.stderr, "refused with a charge: " + extra.strip())
    return good


def tight(exe, pseudo):
    """A limit below what the bands can reach times the electrons still ends the run."""
    al = crystal([[7.65 if i == j else 0 for j in range(3)] for i in range(3)],
                 [["Al", 0, 0, 0], ["Al", 0, 0.5, 0.5], ["Al", 0.5, 0, 0.5], ["Al", 0.5, 0.5, 0]], 20, 14, (2, 2, 2), smearing="cold", width=0.02)
    r = scf(exe, scf_input(al, pseudo).replace("convergence 1e-11", "convergence 1e-13"))
    return check(r["iterations"] < 20, "1e-13 Hartree with 12 electrons: %d iterations" % r["iterations"])


def compute_on(exe, pseudo):
    """The input's choice: the same results; a small calculation stays on the processor; a wrong word stops."""
    for key in ("ECCE_PW_CARD", "ECCE_PW_CARD_FAIL", "ECCE_PW_CARD_MEMORY"):
        os.environ.pop(key, None)
    si = scf_input(crystal(FCC(10.26), [["Si", 0, 0, 0], ["Si", 0.25, 0.25, 0.25]], 20, 5, (2, 2, 2)), pseudo)
    want = scf(exe, si)
    good = True
    for word in ("automatic", "processor", "card"):
        got = scf(exe, si + "compute_on %s\n" % word)
        good &= check(abs(got["energy"]["TOTAL ENERGY"] - want["energy"]["TOTAL ENERGY"]) < 5e-8, word)
        good &= check(word == "card" or "Early iterations" not in got["text"], word + ": on the processor")
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "in")
        with open(path, "w") as out:
            out.write(si + "compute_on gpu\n")
        good &= check("compute_on is automatic, processor or card" in run(exe, path).stderr, "a wrong word")
    return good


def card(exe, pseudo, mode="host", *names):
    """With the card ("host": its kernels on the processor) every result is that of the processor, whatever fails and when."""
    cold = dict(smearing="cold", width=0.02)
    si = crystal(FCC(10.26), [["Si", 0, 0, 0], ["Si", 0.26, 0.25, 0.24]], 24, 5, (2, 2, 2), (.5, .5, .5))
    al = crystal(FCC(7.65), [["Al", 0, 0, 0]], 20, 6, (4, 4, 4), **cold)
    al4 = crystal([[7.65 if i == j else 0 for j in range(3)] for i in range(3)],
                  [["Al", 0.02, 0, 0], ["Al", 0, 0.5, 0.5], ["Al", 0.5, 0, 0.5], ["Al", 0.5, 0.5, 0]], 20, 14, (2, 2, 2), **cold)
    fe = crystal(BCC(5.42), [["Fe", 0, 0, 0]], 60, 12, (4, 4, 4), (.5, .5, .5), **cold)
    o2 = crystal([[10, 0, 0], [0, 9, 0], [0, 0, 9]], [["O", -.115, 0, 0], ["O", .125, 0, 0]], 50, 8, (1, 1, 1))
    ice = crystal([[9, 0, 0], [0, 9, 0], [0, 0, 9]], [["O", 0, 0, 0], ["H", .125, .16, 0], ["H", .125, -.15, 0]], 40, 4, (1, 1, 1))
    both = "forces yes\nstress yes\n"
    iron = "spin yes\nstart_moment Fe 3\n"
    cases = {
        "Si": (si, both, [""] + ["%s:%d" % (s, n) for s, n in (("prepare", 1), ("solve", 1), ("solve", 2), ("solve", 5), ("density", 1), ("density", 4), ("density", 7),
                                                              ("electrons", 1), ("electrons", 3), ("finish", 1), ("finish", 2))] + ["memory 0"]),
        "Al": (al4, both, ["", "solve:3", "density:1", "density:6", "electrons:4", "finish:1"]),
        "Al, one atom": (al, both, ["", "density:9"]),
        "Fe": (fe, iron + both, ["", "solve:9", "density:6", "electrons:5", "finish:3"]),
        "O2, moment 2": (o2, "spin yes\ntotal_moment 2\n" + both, ["", "density:4"]),
        "water": (ice, both, ["", "electrons:2"]),
        "Si, relax": (si, "relax atoms\n", ["", "solve:20", "density:30", "finish:4", "prepare:2"]),
        "Si, cell": (si, "relax cell\n", ["", "density:30"]),
        "Al, relax": (al4, "relax atoms\n", ["", "density:30"]),
        "SiC, vibrations": (crystal(FCC(8.24), [["Si", 0, 0, 0], ["C", 0.25, 0.25, 0.25]], 40, 5, (2, 2, 2)), "vibrations yes\n", ["", "solve:30"]),
        # so little memory that the projectors take turns; a case of its own for a real card
        "turns": (al4, both, ["memory"]),
    }
    good = True
    # The error of the forces goes with the root of that of the energy: 1e-11 Hartree leaves molecules 1e-6 Ry/bohr.
    fine = lambda text: text.replace("convergence 1e-11", "convergence 1e-13")
    names = names or list(cases)
    for name in names:
        c, extra, failures = cases[name]
        # The baseline must not depend on what the caller has set.
        for key in ("ECCE_PW_CARD", "ECCE_PW_CARD_FAIL", "ECCE_PW_CARD_MEMORY"):
            os.environ.pop(key, None)
        want = scf(exe, fine(scf_input(c, pseudo, extra)))
        steps = read_steps(want["text"]) if "relax" in extra else []
        for failure in failures:
            os.environ["ECCE_PW_CARD"] = mode
            os.environ.pop("ECCE_PW_CARD_FAIL", None)
            os.environ.pop("ECCE_PW_CARD_MEMORY", None)
            if failure.startswith("memory"):
                os.environ["ECCE_PW_CARD_MEMORY"] = failure[6:].strip() or "8"
            elif failure:
                os.environ["ECCE_PW_CARD_FAIL"] = failure
            got = scf(exe, fine(scf_input(c, pseudo, extra)))
            energy = 2 * abs(got["energy"]["TOTAL ENERGY"] - want["energy"]["TOTAL ENERGY"])
            within = abs(got["harris"] - want["harris"])   # its bands, density and occupations belong together
            force = stress = 0
            if steps:
                found = read_steps(got["text"])
                force = 2 * max(abs(x - y) for a, b in zip(found[0]["forces"], steps[0]["forces"]) for x, y in zip(a, b))
                stress = len(found) - len(steps)
            elif "forces" in extra:
                force = 2 * max(abs(x - y) for a, b in zip(read_forces(got)[0], read_forces(want)[0]) for x, y in zip(a, b))
                stress = max(abs(x - y) for x, y in zip(read_stress(got), read_stress(want)))
            else:
                force = 1e-6 * max(abs(x - y) for x, y in zip(read_vibrations(got["text"])[0], read_vibrations(want["text"])[0])) / 0.05
            # The card did take part, and its failure was noticed.
            used = "Early iterations run on" in got["errors"] or failure in ("prepare:1", "memory 0")
            if failure == "memory":
                used = "take turns" in got["errors"]
            good &= check(used and ("goes on on the processor" in got["errors"]) == (failure not in ("", "memory")), "the card in " + name + " " + failure)
            moment = [float(re.search(r"Total magnetisation +(\S+)", r["text"]).group(1)) for r in (got, want)] if "spin" in extra else [0, 0]
            good &= check(energy < 1e-7 and force < 1e-6 and within < 1e-7 and abs(moment[0] - moment[1]) < 1e-4 and (stress < 0.01 or bool(steps)),
                          "%s, %s" % (name, failure or "no failure"))
            print("%-16s %-12s dE %.1e Ry, dF %.1e Ry/bohr, dS %.1e, Harris %.0e, %d/%d iterations, %.1f/%.1f s" % (
                name, failure, energy, force, stress, within, got["iterations"], want["iterations"], got["wall"], want["wall"]), flush=True)
    return good


if __name__ == "__main__":
    tests = {"files": files, "reference": reference, "scf_reference": scf_reference, "metals_reference": metals_reference, "metals": metals,
             "scf_invariance": scf_invariance, "scf_cutoff": scf_cutoff, "scf_input": scf_input_errors, "symmetry": symmetry, "symmetry_dos_relax": symmetry_dos_relax,
             "forces": forces, "forces_reference": forces_reference, "stress_reference": stress_reference, "relax": relax, "relax_cell": relax_cell, "relax_reference": relax_reference,
            
             "bands": bands, "bands_reference": bands_reference,
             "dos": dos, "dos_parts": dos_parts, "dos_electrons": dos_electrons, "dos_reference": dos_reference,
             "spin": spin, "spin_reference": spin_reference, "vibrations": vibrations, "charge": charge, "card": card, "tight": tight, "compute_on": compute_on}
    ok = tests[sys.argv[3]](sys.argv[1], sys.argv[2], *sys.argv[4:])
    print("ok" if ok else "FAIL")
    sys.exit(0 if ok else 1)
