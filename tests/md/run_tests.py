#!/usr/bin/env python3
"""ecce-md run as a program.

usage: run_tests.py ECCE-MD nve|nvt|npt|conserved|threads|restart|minimize|input|reference|lammps|speed
nvt and npt compare averages with long LAMMPS runs (ensemble_reference.json,
written by validate_ensembles.py), in standard errors from block averages.
reference compares with stored LAMMPS numbers (lammps_reference.json); lammps
runs lmp on the same configurations now, exit 77 (skip) without it, and
`lammps --store` rewrites the file.
"""
import json
import math
import os
import random
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REFERENCE = os.path.join(HERE, "lammps_reference.json")
ENSEMBLES = os.path.join(HERE, "ensemble_reference.json")
BAR = 16.6053906717          # bar per kJ/mol/nm^3, as src/md/units.hpp
BOLTZMANN = 8.314462618e-3  # kJ/mol/K
COULOMB = 138.935458         # kJ mol^-1 nm e^-2
ARGON = "types\nAr 39.948 0 0.3405 0.99607\nend\n"
failures = 0


def check(what, value, limit):
    global failures
    ok = value <= limit
    failures += not ok
    print("%-4s %-56s %.3e (limit %.0e)" % ("ok" if ok else "FAIL", what, value, limit))


def run(exe, text, work, threads=1, expect=0):
    path = os.path.join(work, "in.md")
    with open(path, "w") as f:
        f.write(text)
    p = subprocess.run([exe, "--threads", str(threads), path], cwd=work, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, universal_newlines=True)
    if p.returncode != expect:
        sys.exit("FAIL exit %d, expected %d\n%s%s" % (p.returncode, expect, p.stdout[-2000:], p.stderr))
    return p.stdout + p.stderr


def table(out):
    rows, on = [], False
    for line in out.splitlines():
        w = line.split()
        if w[:2] == ["step", "time"]:
            on = True
        elif on and not w:
            break
        elif on:
            rows.append([float(x) for x in w])
    return rows


def value(out, key):
    for line in out.splitlines():
        if line.strip().startswith(key + " "):
            return line.strip()[len(key):].split()
    sys.exit("FAIL no '%s' in the output" % key)


def forces(out):
    rows = out.split("Forces (kJ/mol/nm)\n")[1].split("end")[0].splitlines()
    return [[float(x) for x in r.split()[2:5]] for r in rows]


def fcc(n, density):
    """Argon on an fcc lattice of n^3 cells; density in atoms per nm^3."""
    a = (4 / density) ** (1 / 3)
    base = [(0, 0, 0), (.5, .5, 0), (.5, 0, .5), (0, .5, .5)]
    xyz = [((i + b[0]) * a, (j + b[1]) * a, (k + b[2]) * a)
           for i in range(n) for j in range(n) for k in range(n) for b in base]
    return n * a, xyz


def atoms(rows):
    return "atoms\n" + "".join("%s %.15g %.15g %.15g\n" % ((t,) + tuple(x)) for t, x in rows) + "end\n"


def argon(n=6, density=20.7):
    box, xyz = fcc(n, density)
    return ("box %.15g\n" % box) + ARGON + atoms([("Ar", x) for x in xyz])


def nve(exe, work):
    """864 argon atoms at 94 K and 1.37 g/cm^3 (Rahman's liquid), 20 ps."""
    system = argon()
    run(exe, "runtype md\ntimestep 0.004\nsteps 5000\ntemperature 175\ncutoff 1.1\n"
        "write_restart start.rst\n" + system, work, 4)
    rms, last = {}, None
    for dt in (0.008, 0.004, 0.002):
        out = run(exe, "runtype md\ntimestep %g\nsteps %d\ncutoff 1.1\nread_restart start.rst\n" % (dt, round(20 / dt))
                  + ARGON, work, 4)
        rms[dt] = float(value(out, "total")[2])
        mean = value(out, "temperature")
        drift = float(value(out, "energy drift")[0])
        kinetic = float(value(out, "kinetic")[1])
        print("     dt %g ps: T %s K, rms of the total energy %.5f kJ/mol, drift %.2e kJ/mol/ps/atom"
              % (dt, mean[1], rms[dt], drift))
        last = (rms[dt], kinetic, drift)
    check("2 fs: rms of the total energy / kinetic energy", last[0] / last[1], 1e-4)
    check("2 fs: drift over 20 ps / kinetic energy per atom", abs(last[2]) * 20 * 864 / last[1], 1e-4)
    # The error of velocity Verlet goes as dt^2: a factor of 4 per halving.
    for a, b in ((0.008, 0.004), (0.004, 0.002)):
        r = rms[a] / rms[b]
        print("     rms(%g)/rms(%g) = %.2f" % (a, b, r))
        check("rms goes as dt^2 (%g to %g ps)" % (a, b), abs(r - 4), 1.0)
    p = [abs(float(x)) for x in value(out, "momentum")[:3]]
    check("momentum after 20 ps, u nm/ps", max(p), 1e-8)


# The state of the ensemble tests: 500 argon atoms, a dense fluid well above
# the triple point (kT = epsilon), which forgets its start within a few ps.
FLUID_T, FLUID_CUT, FLUID_N, FLUID_DT = 120.0, 0.85, 5, 0.004


def fluid(exe, work, density, ps, extra="", threads=4, equil=20.0, dt=FLUID_DT, every=5):
    """Rows of the energy table after equil ps."""
    text = ("runtype md\nensemble nvt\ntimestep %g\nsteps %d\ntemperature %g\ncutoff %g\nthermo_every %d\n%s"
            % (dt, round((ps + equil) / dt), FLUID_T, FLUID_CUT, every, extra)) + argon(FLUID_N, density)
    return [r for r in table(run(exe, text, work, threads)) if r[1] >= equil]


def block(x, blocks=25):
    """Mean and its standard error."""
    n = len(x) // blocks
    m = [sum(x[i * n:(i + 1) * n]) / n for i in range(blocks)]
    mean = sum(m) / blocks
    return mean, math.sqrt(sum((a - mean) ** 2 for a in m) / (blocks * (blocks - 1)))


def agree(what, ours, theirs, sharp):
    """Both (value, error); sharp: the largest relative error of a useful test."""
    err = math.hypot(ours[1], theirs[1])
    print("     %s: %.5g +- %.2g, expected %.5g +- %.2g" % ((what,) + tuple(ours) + tuple(theirs)))
    check("  deviation in standard errors", abs(ours[0] - theirs[0]) / err, 4)
    check("  relative standard error", err / abs(theirs[0]), sharp)


def canonical_kinetic(rows, sharp):
    dof, kt = 3 * 4 * FLUID_N ** 3 - 3, BOLTZMANN * FLUID_T
    k0 = dof * kt / 2
    agree("mean kinetic energy, kJ/mol", block([r[4] for r in rows]), (k0, 0), sharp / 20)
    # An NVE run would give about half of this variance.
    agree("variance / (dof (kT)^2/2)", block([(r[4] - k0) ** 2 / (dof * kt * kt / 2) for r in rows]), (1, 0), sharp)


def eos(stored):
    """Pressure of the fluid as a function of density, a parabola through the LAMMPS points
    (least squares about 20 atoms/nm^3)."""
    pts = [(p["density"] - 20, p["pressure"][0]) for p in stored["points"]]
    s = [sum(x ** k for x, _ in pts) for k in range(5)]
    t = [sum(y * x ** k for x, y in pts) for k in range(3)]
    m = [[s[i + j] for j in range(3)] + [t[i]] for i in range(3)]
    for i in range(3):
        m[i] = [a / m[i][i] for a in m[i]]
        for j in range(3):
            if j != i:
                m[j] = [a - m[j][i] * b for a, b in zip(m[j], m[i])]
    return lambda rho: m[0][3] + m[1][3] * (rho - 20) + m[2][3] * (rho - 20) ** 2


def npt_expected(pressure, p0):
    """Mean density and variance of V over its mean, from p(V) ~ exp((integral P dV - P0 V)/kT)."""
    n, kt = 4 * FLUID_N ** 3, BOLTZMANN * FLUID_T * BAR
    v = [n / 24 + i * (n / 16 - n / 24) / 20000 for i in range(20001)]
    w, logs = 0.0, []
    for a, b in zip(v, v[1:]):
        logs.append(w)
        w += (pressure(2 * n / (a + b)) - p0) * (b - a) / kt
    top = max(logs)
    p = [math.exp(x - top) for x in logs]
    norm = sum(p)
    mean = sum(a * x for a, x in zip(v, p)) / norm
    return sum(n / a * x for a, x in zip(v, p)) / norm, sum((a - mean) ** 2 * x for a, x in zip(v, p)) / norm / mean


def ensembles():
    with open(ENSEMBLES) as f:
        return json.load(f)


def compare_nvt(rows, point, sharp):
    canonical_kinetic(rows, 3 * sharp)
    agree("potential energy, kJ/mol", block([r[3] for r in rows]), point["potential"], sharp / 10)
    agree("pressure, bar", block([r[8] for r in rows]), point["pressure"], sharp)


def compare_npt(rows, stored, p0, sharp):
    canonical_kinetic(rows, 3 * sharp)
    n = 4 * FLUID_N ** 3
    pressure = eos(stored)
    density, var = npt_expected(pressure, p0)
    agree("mean pressure, bar", block([r[8] for r in rows]), (p0, 0), sharp)
    # The error of the expected density is that of the LAMMPS pressure over the slope.
    slope = (pressure(density + .1) - pressure(density - .1)) / .2
    err = max(p["pressure"][1] for p in stored["points"]) / slope
    agree("mean density, 1/nm^3", block([n / r[10] for r in rows]), (density, err), sharp / 10)
    v = [r[10] for r in rows]
    mean = sum(v) / len(v)
    kt = BOLTZMANN * FLUID_T * BAR
    agree("compressibility from the volume, 1e-4/bar", block([(x - mean) ** 2 / mean / kt * 1e4 for x in v]),
          (var / kt * 1e4, 0.03 * var / kt * 1e4), 6 * sharp)


NPT = "ensemble npt\npressure %g\nbarostat_tau 0.5\ncompressibility 1.5e-4\n"


def nvt(exe, work):
    point = [p for p in ensembles()["points"] if p["density"] == 20][0]
    compare_nvt(fluid(exe, work, 20, 200, "seed 3\n"), point, 0.04)


def npt(exe, work):
    stored = ensembles()
    p0 = round([p for p in stored["points"] if p["density"] == 20][0]["pressure"][0])
    # Started 4 % too thin.
    compare_npt(fluid(exe, work, 19.2, 250, "seed 4\n" + NPT % p0), stored, p0, 0.05)


def conserved(exe, work):
    """The conserved quantity of both ensembles gets better with a shorter time step."""
    fluid(exe, work, 20, 0, "write_restart start.rst\n")
    for name, extra, limit in (("nvt", "ensemble nvt\n", 0.2), ("npt", NPT % 500, 0.4)):
        rms = []
        for dt in (0.008, 0.004, 0.002):
            out = run(exe, "runtype md\ntimestep %g\nsteps %d\ntemperature %g\ncutoff %g\nread_restart start.rst\n%s"
                      % (dt, round(40 / dt), FLUID_T, FLUID_CUT, extra) + ARGON, work, 4)
            c, total = float(value(out, "conserved")[2]), float(value(out, "total")[2])
            drift = float(value(out, "conserved drift")[0]) * 40 * 500
            print("     %s, dt %g ps: rms of the conserved quantity %.5f kJ/mol (total energy %.1f), drift in 40 ps %.4f"
                  % (name, dt, c, total, drift))
            rms.append(c)
        # Verlet's part goes as dt^2 and does not grow; the barostat's adds up at
        # random, as dt, so there a factor of 4 is the least to expect.
        check(name + ": rms conserved / rms total energy, 2 fs", rms[2] / total, 1e-2)
        check(name + ": rms at 2 fs / rms at 8 fs", rms[2] / rms[0], limit)


def salt(n=4):
    rng = random.Random(3)
    d = 0.29
    rows = [("Na" if (i + j + k) % 2 else "Cl", [c * d + 0.04 * (rng.random() - 0.5) for c in (i, j, k)])
            for i in range(2 * n) for j in range(2 * n) for k in range(2 * n)]
    return ("box %.15g\ntypes\nNa 22.99 1 0.2160 1.4755\nCl 35.453 -1 0.4830 0.0535\nend\n" % (2 * n * d)) + atoms(rows)


def threads(exe, work):
    for name, system, cut in (("argon", argon(), 1.1), ("NaCl", salt(), 1.0),
                              ("NaCl npt", "ensemble npt\npressure 1000\n" + salt(), 1.0)):
        text = ("runtype md\ntimestep 0.002\nsteps 200\ntemperature 200\nthermo_every 10\nprint_forces yes\ncutoff %g\n"
                % cut) + system
        one, four = run(exe, text, work, 1), run(exe, text, work, 4)
        if "threads 1\n" not in one:
            sys.exit("FAIL --threads 1 was ignored")
        if "threads 4\n" not in four:
            print("SKIP this ecce-md was built without OpenMP")
            sys.exit(77)
        e = max(abs(a[k] - b[k]) for a, b in zip(table(one), table(four)) for k in (3, 4, 5))
        scale = max(abs(r[3]) for r in table(one))
        check(name + ": energies on 1 and 4 threads, 200 steps", e / scale, 1e-9)
        f1, f4 = forces(one), forces(four)
        big = max(abs(x) for a in f1 for x in a)
        check(name + ": forces after 200 steps", max(abs(x - y) for a, b in zip(f1, f4) for x, y in zip(a, b)) / big, 1e-7)
        check(name + ": 4 threads twice give the same text",
              float(four.split("neighbour list")[0] != run(exe, text, work, 4).split("neighbour list")[0]), 0)


def restart(exe, work):
    head = "runtype md\ntimestep 0.002\nthermo_every 50\ncutoff 1.0\nprint_forces yes\n"
    system = salt()
    whole = run(exe, head + "temperature 300\nsteps 400\n" + system, work, 2)
    run(exe, head + "temperature 300\nsteps 200\nwrite_restart half.rst\n" + system, work, 2)
    types = "types" + system.split("types")[1].split("atoms")[0]
    rest = run(exe, head + "steps 200\nread_restart half.rst\n" + types, work, 2)
    a, b = table(whole)[4:], table(rest)
    check("step and time go on", float([r[:2] for r in a] != [r[:2] for r in b]), 0)
    scale = abs(a[0][3])
    check("energies of the second half", max(abs(x[k] - y[k]) for x, y in zip(a, b) for k in (3, 4, 5)) / scale, 1e-9)
    fa, fb = forces(whole), forces(rest)
    big = max(abs(x) for r in fa for x in r)
    check("forces at the end", max(abs(x - y) for p, q in zip(fa, fb) for x, y in zip(p, q)) / big, 1e-7)


    # With a rebuilt list at every checkpoint the continued run has the same bits.
    head += "ensemble npt\npressure 1000\ntemperature 300\nrestart_every 200\nwrite_restart %s.rst\nsteps %d\n"
    # A thin start, so that the barostat has work to do.
    whole = run(exe, head % ("whole", 400) + system, work, 2)
    run(exe, head % ("half", 200) + "seed 1\n" + system, work, 2)
    rest = run(exe, head % ("rest", 200) + "read_restart half.rst\n" + types, work, 2)
    a, b = [[r for r in o.split("Averages")[0].splitlines() if r.split()[:1] in (["250"], ["400"])] for o in (whole, rest)]
    check("npt: the same table from the checkpoint", float(len(a) != 2 or a != b), 0)
    ends = []
    for name in ("whole", "rest"):
        with open(os.path.join(work, name + ".rst")) as f:
            ends.append(f.read().splitlines()[2:])
    check("npt: the same bits at the end", float(ends[0] != ends[1]), 0)


def minimize(exe, work):
    # Three argon atoms: an equilateral triangle, -3 epsilon.
    trio = ARGON + atoms([("Ar", (0, 0, 0)), ("Ar", (.3, 0, 0)), ("Ar", (.1, .5, .1))])
    for m in ("fire", "sd"):
        out = run(exe, "runtype minimize\nminimizer %s\nmin_fmax 0.001\nmin_steps 20000\n" % m + trio, work)
        check("Ar3, %s: energy + 3 epsilon" % m, abs(float(value(out, "potential")[0]) + 3 * 0.99607), 1e-7)
    # A distorted crystal goes back to the lattice: every force zero, one energy.
    e = []
    for m in ("fire", "sd"):
        out = run(exe, "runtype minimize\nminimizer %s\nmin_fmax 0.5\nmin_steps 20000\ncutoff 1.0\n" % m + salt(), work)
        e.append(float(value(out, "potential")[0]))
        check("NaCl, %s: largest force, kJ/mol/nm" % m, float(out.split("largest force ")[1].split()[0]), 0.5)
    print("     NaCl lattice %.4f and %.4f kJ/mol per ion pair" % (e[0] / 256, e[1] / 256))
    check("both minimisers find the same lattice", abs(e[0] - e[1]) / abs(e[0]), 1e-6)
    run(exe, "runtype minimize\nmin_steps 2\nmin_fmax 0.001\n" + trio, work, expect=241)


def bad_input(exe, work):
    """Mistakes are named, with the line; the trajectory is a .gro file."""
    ok = ARGON + atoms([("Ar", (0, 0, 0)), ("Ar", (.4, 0, 0))])
    for text, words in ((ok + "tempratur 300\n", "input line 8: unknown keyword 'tempratur'"),
                        ("timestep fast\n" + ok, "input line 1: 'fast' is not a number"),
                        ("box 1.5\n" + ok, "longer than half the shortest box edge"),
                        (ok.replace("Ar 0.4", "Kr 0.4"), "atom type 'Kr' is not in the types block"),
                        (ok.replace("Ar 0.4", "Ar 0"), "two atoms are at the same place"),
                        ("runtype md\nensemble nvt\n" + ok, "ensemble nvt and npt need a temperature"),
                        ("runtype md\nensemble npt\ntemperature 90\n" + ok, "ensemble npt needs a box"),
                        ("runtype md\nensemble npt\ntemperature 90\nbox 2.1\npressure 1e6\n" + ok, "the barostat wants to change"),
                        (ok[:-4], "the atoms block has no end line")):
        out = run(exe, text, work, expect=1)
        check("says: " + words[:48], float(words not in out), 0)
    run(exe, "runtype md\nsteps 20\nbox 2.5 2.6 2.7\ntemperature 100\ntrajectory t.gro\ntrajectory_every 10\n" + ok, work)
    with open(os.path.join(work, "t.gro")) as f:
        lines = f.read().splitlines()
    check("three frames of 2 atoms", abs(len(lines) - 15), 0)
    x = [float(lines[3][20 + 8 * k:28 + 8 * k]) for k in range(6)]
    check("the second atom starts at 0.4 nm", abs(x[0] - 0.4), 1e-9)


def cases():
    """Configurations both programs get; the generator is Python's own and stable."""
    rng = random.Random(1178)
    box, xyz = fcc(5, 20.7)
    ar = [(0, [c + 0.08 * (rng.random() - 0.5) for c in x]) for x in xyz]
    d = 0.33
    mix = [((i + j + k) % 2, [c * d + 0.06 * (rng.random() - 0.5) for c in (i, j, k)])
           for i in range(8) for j in range(8) for k in range(8)]
    artypes = [("Ar", 39.948, 0.0, 0.3405, 0.99607)]
    ions = [("A", 22.99, 0.7, 0.22, 1.1), ("B", 35.453, -0.7, 0.40, 0.45)]
    return {"argon, shifted": (box, artypes, ar, "shift", "lorentz-berthelot"),
            "argon, tail correction": (box, artypes, ar, "tail", "lorentz-berthelot"),
            "ions, lorentz-berthelot": (8 * d, ions, mix, "cut", "lorentz-berthelot"),
            "ions, geometric": (8 * d, ions, mix, "cut", "geometric")}


def ours(exe, work, case):
    box, types, rows, lj, mixing = case
    out = run(exe, "box %.15g\ncutoff 1.05\nlj_cutoff %s\nmixing %s\newald_accuracy 1e-9\nprint_forces yes\ntypes\n%send\n"
              % (box, lj, mixing, "".join("%s %g %g %g %g\n" % t for t in types))
              + atoms([(types[t][0], x) for t, x in rows]), work)
    return {"energy": float(value(out, "potential")[0]), "pressure": float(value(out, "pressure")[0]),
            "forces": forces(out)}


def lammps(lmp, work, case):
    # units lj with kJ/mol, nm and u as the reduced units: no conversion
    # constant of either program enters; charges carry sqrt(COULOMB).
    box, types, rows, lj, mixing = case
    charged = any(t[2] for t in types)
    with open(os.path.join(work, "data"), "w") as f:
        f.write("ecce-md test\n\n%d atoms\n%d atom types\n" % (len(rows), len(types)))
        for a in "xyz":
            f.write("0 %.15g %slo %shi\n" % (box, a, a))
        f.write("\nMasses\n\n" + "".join("%d %g\n" % (i + 1, t[1]) for i, t in enumerate(types)))
        f.write("\nAtoms # charge\n\n")
        for i, (t, x) in enumerate(rows):
            f.write("%d %d %.17g %.15g %.15g %.15g\n" % ((i + 1, t + 1, types[t][2] * math.sqrt(COULOMB)) + tuple(x)))
    with open(os.path.join(work, "in.lmp"), "w") as f:
        f.write("units lj\natom_style charge\nboundary p p p\nread_data data\n")
        f.write("pair_style %s 1.05\n" % ("lj/cut/coul/long" if charged else "lj/cut"))
        if charged:
            # Outside its table lmp takes erfc from a formula good to 1e-7 only;
            # the default table begins at sqrt(2) length units, past the cutoff.
            f.write("kspace_style ewald 1e-9\npair_modify table 20 tabinner 0.15\n")
        f.write("pair_modify shift %s tail %s mix %s\n" % ("yes" if lj == "shift" else "no", "yes" if lj == "tail" else "no",
                                                           "geometric" if mixing == "geometric" else "arithmetic"))
        f.write("".join("pair_coeff %d %d %g %g\n" % (i + 1, i + 1, t[4], t[3]) for i, t in enumerate(types)))
        f.write('thermo_style custom step pe press\nthermo_modify norm no format float %.15g\n'
                'dump d all custom 1 forces id fx fy fz\ndump_modify d sort id format float %.15g\nrun 0\n'
                'variable e equal pe\nvariable p equal press\nprint "RESULT $(v_e:%.15g) $(v_p:%.15g)"\n')
    p = subprocess.run([lmp, "-in", "in.lmp", "-log", "none"], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       universal_newlines=True, env=dict(os.environ, OMP_NUM_THREADS="1"))
    line = [r for r in p.stdout.splitlines() if r.startswith("RESULT ")]
    if p.returncode or not line:
        sys.exit("FAIL lmp:\n" + p.stdout[-2000:])
    e, pr = map(float, line[0].split()[1:3])
    with open(os.path.join(work, "forces")) as f:
        rows = f.read().split("fz\n")[1].splitlines()
    return {"energy": e, "pressure": pr * BAR, "forces": [[float(x) for x in r.split()[1:4]] for r in rows]}


def compare(name, a, b):
    check(name + ": energy", abs(a["energy"] / b["energy"] - 1), 1e-7)
    check(name + ": pressure", abs(a["pressure"] / b["pressure"] - 1), 1e-6)
    rms = math.sqrt(sum(x * x for r in b["forces"] for x in r) / (3 * len(b["forces"])))
    check(name + ": largest force difference / rms force",
          max(abs(x - y) for p, q in zip(a["forces"], b["forces"]) for x, y in zip(p, q)) / rms, 1e-6)


def reference(exe, work):
    with open(REFERENCE) as f:
        stored = json.load(f)
    for name, case in cases().items():
        print("     %s: %.6f kJ/mol, %.4f bar" % (name, stored[name]["energy"], stored[name]["pressure"]))
        compare(name, ours(exe, work, case), stored[name])


def live(exe, work):
    lmp = shutil.which("lmp")
    if not lmp:
        print("SKIP no lmp")
        sys.exit(77)
    result = {name: lammps(lmp, work, case) for name, case in cases().items()}
    for name, case in cases().items():
        compare(name, ours(exe, work, case), result[name])
    if "--store" in sys.argv:
        for r in result.values():
            r["forces"] = [[float("%.10g" % x) for x in f] for f in r["forces"][:20]]
        with open(REFERENCE, "w") as f:
            json.dump(result, f, indent=0)
            f.write("\n")


def speed(exe, work):
    """Not a test: steps per second of liquid argon, cutoff 0.85 nm (2.5 sigma)."""
    for n, keep in ((7, 1000), (11, 5000)):
        # An fcc lattice has 4 n^3 sites; leaving some empty gives a round number.
        box, xyz = fcc(n, 20.7 * 4 * n ** 3 / keep)
        random.Random(1).shuffle(xyz)
        text = "runtype md\ntimestep 0.002\nsteps 4000\ntemperature 180\ncutoff 0.85\nthermo_every 1000\nbox %.15g\n" % box + ARGON \
            + atoms([("Ar", x) for x in xyz[:keep]])
        for t in (1, 4):
            out = run(exe, text, work, t)
            print("%5d atoms, %d threads: %s" % (keep, t, out.split(" s, ")[-1].splitlines()[0]))


if __name__ == "__main__":
    kinds = {"nve": nve, "nvt": nvt, "npt": npt, "conserved": conserved, "threads": threads, "restart": restart, "minimize": minimize, "input": bad_input,
             "reference": reference, "lammps": live, "speed": speed}
    if len(sys.argv) < 3 or sys.argv[2] not in kinds:
        sys.exit(__doc__)
    with tempfile.TemporaryDirectory() as tmp:
        kinds[sys.argv[2]](os.path.abspath(sys.argv[1]), tmp)
    print("%d failure(s)" % failures)
    sys.exit(failures != 0)
