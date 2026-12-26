#!/usr/bin/env python3
"""Beads in ecce-md: bead_tests.py <ecce-md> <group>

beads         the energy and forces LAMMPS gave for stored arrangements, forces
              against differences of the energy, energy drift, the same run with
              more threads and through a restart, wrong input
beads_melt    chain sizes and pressure of a melt against stored LAMMPS runs
beads_sheet   a bilayer of lipids stays one, and falls apart without attraction
beads_lammps  runs lmp on the same arrangements now, exit 77 (skip) without it
reference     writes bead_reference.json anew (needs lmp; some minutes)
"""
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile

import run_tests as t

sys.path.insert(0, os.path.join(t.HERE, "..", "..", "scripts", "parsers"))
REFERENCE = os.path.join(t.HERE, "bead_reference.json")
SEEDS = 4
MELT = """model kremer-grest
chain polymer bead 16
scatter polymer 32
box density 0.85
runtype md
ensemble nvt
temperature 1
thermo_every 10000
"""
# Molecules, for a random start (STARTS) or a stored restart file.
HEADS = {"melt": "model kremer-grest\nchain polymer bead 8\n", "lipids": "model cooke-lipid\n"}
STARTS = {"melt": "scatter polymer 12\nbox density 0.85\ntemperature 1\n",
          "lipids": "scatter lipid 40\nbox density 0.4\ntemperature 1.1\n"}


def result(out):
    rows = out.split("Forces (epsilon/sigma)\n")[1].split("end")[0].splitlines()
    return {"energy": float(t.value(out, "potential")[0]), "pressure": float(t.value(out, "over atoms")[0]),
            "forces": [[float(x) for x in r.split()[2:5]] for r in rows]}


def start(exe, work, name):
    """The text of a restart file after 200 steps of md, without velocities."""
    t.run(exe, HEADS[name] + STARTS[name] + "runtype md\nensemble nvt\nsteps 200\nwrite_restart s.rst\n", work)
    with open(os.path.join(work, "s.rst")) as f:
        rows = f.read().splitlines()
    at = [i for i, r in enumerate(rows) if r.startswith("atoms")][0] + 1
    for i in range(at, len(rows)):
        w = rows[i].split()
        rows[i] = " ".join(w[:1] + ["%.12f" % float(x) for x in w[1:4]] + ["0", "0", "0"] + w[7:])
    return "\n".join(rows) + "\n"


def ours(exe, work, name, text):
    with open(os.path.join(work, "c.rst"), "w") as f:
        f.write(text)
    return result(t.run(exe, HEADS[name] + "read_restart c.rst\nprint_forces yes\n", work))


def lammps(work, commands, more=()):
    with open(os.path.join(work, "in.lmp"), "w") as f:
        f.write("\n".join(commands) + "\n")
    p = subprocess.run(["lmp", "-in", "in.lmp", "-log", "none"], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       universal_newlines=True, env=dict(os.environ, OMP_NUM_THREADS="1"))
    if p.returncode:
        sys.exit("FAIL lmp:\n" + p.stdout[-2000:])
    return p.stdout


def lammps_forces(work, name, text):
    with open(os.path.join(work, "c.rst"), "w") as f:
        f.write(text)
    box, x, _ = t.restart_atoms(os.path.join(work, "c.rst"))
    size, types = (8, [1] * 8) if name == "melt" else (3, [1, 2, 2])
    links = [(i, i + 1, 1) for i in range(1, len(x)) if i % size]
    if name == "lipids":
        links += [(i, i + 2, 2) for i in range(1, len(x), 3)]
    with open(os.path.join(work, "data"), "w") as f:
        f.write("beads\n\n%d atoms\n%d bonds\n2 atom types\n2 bond types\n" % (len(x), len(links)))
        f.write("".join("0 %.17g %slo %shi\n" % (box[k], c, c) for k, c in enumerate("xyz")))
        f.write("\nMasses\n\n1 1\n2 1\n\nAtoms # bond\n\n")
        f.write("".join("%d %d %d %.12f %.12f %.12f\n" % ((i + 1, i // size + 1, types[i % size]) + tuple(r))
                        for i, r in enumerate(x)))
        f.write("\nBonds\n\n" + "".join("%d %d %d %d\n" % (n + 1, k, i, j) for n, (i, j, k) in enumerate(links)))
    c = 2 ** (1 / 6)
    if name == "melt":
        # The model as LAMMPS users write it.
        field = ["special_bonds fene", "bond_style hybrid fene harmonic", "read_data data",
                 "pair_style lj/cut %.17g" % c, "pair_modify shift yes", "pair_coeff * * 1 1",
                 "bond_coeff 1 fene 30 1.5 1 1", "bond_coeff 2 harmonic 0 1"]
    else:
        # No pair is left out; the fene bond without its own repulsion.
        w = "pair_coeff %s 1 %.17g %.17g wca"
        field = ["special_bonds lj 1 1 1", "bond_style hybrid fene harmonic", "read_data data",
                 "pair_style cosine/squared 3", w % ("1 1", 0.95 * c, 0.95 * c), w % ("1 2", 0.95 * c, 0.95 * c),
                 w % ("2 2", c, c + 1.6), "bond_coeff 1 fene 30 1.5 0 1", "bond_coeff 2 harmonic 5 4"]
    out = lammps(work, ["units lj", "atom_style bond", "boundary p p p"] + field +
                 ["comm_modify cutoff 5", "thermo_modify norm no", "dump d all custom 1 forces id fx fy fz",
                  "dump_modify d sort id format float %.17g", "run 0", "variable e equal pe", "variable p equal press",
                  'print "RESULT $(v_e:%.17g) $(v_p:%.17g)"'])
    e, p = [r for r in out.splitlines() if r.startswith("RESULT ")][0].split()[1:3]
    with open(os.path.join(work, "forces")) as f:
        rows = f.read().split("fz\n")[1].splitlines()
    return {"energy": float(e), "pressure": float(p), "forces": [[float(v) for v in r.split()[1:4]] for r in rows]}


def compare(name, a, b):
    t.check(name + ": energy, relative", abs(a["energy"] / b["energy"] - 1), 1e-8)
    # The pressure is a difference of large sums, printed with 8 decimals.
    t.check(name + ": pressure", abs(a["pressure"] - b["pressure"]), 1e-6)
    top = max(abs(x) for r in b["forces"] for x in r)
    t.check(name + ": forces, relative to the largest",
            max(abs(x - y) for r, q in zip(a["forces"], b["forces"]) for x, y in zip(r, q)) / top, 1e-8)


def beads(exe, work):
    with open(REFERENCE) as f:
        stored = json.load(f)
    for name in HEADS:
        case = stored[name]
        now = ours(exe, work, name, case["restart"])
        compare(name + " against stored LAMMPS", now, case)

        rows = case["restart"].splitlines()
        at = [i for i, r in enumerate(rows) if r.startswith("atoms")][0] + 1
        worst, h = 0, 1e-5
        for i, k in ((0, 0), (1, 1), (2, 2), (7, 0), (11, 1), (30, 2)):
            e = []
            for sign in (1, -1):
                w = rows[at + i].split()
                w[1 + k] = "%.12f" % (float(w[1 + k]) + sign * h)
                e.append(ours(exe, work, name, "\n".join(rows[:at + i] + [" ".join(w)] + rows[at + i + 1:]))["energy"])
            worst = max(worst, abs((e[1] - e[0]) / (2 * h) - now["forces"][i][k]))
        t.check(name + ": force against differences of the energy", worst, 1e-4)

        text = HEADS[name] + STARTS[name] + "runtype md\nthermo_every 1000\n"
        out = t.run(exe, text + "ensemble nve\ntimestep 0.0025\nsteps 20000\n", work, 2)
        # The fitted slope: single energies also fluctuate with the time step.
        t.check(name + ": energy drift, epsilon per tau and bead", abs(float(t.value(out, "energy drift")[0])), 1e-5)

        text += "ensemble nvt\nseed 5\n"
        # The noise is the same, sums differ in the last bits.  From one
        # arrangement and a short run: a melt amplifies such differences.
        with open(os.path.join(work, "c.rst"), "w") as f:
            f.write(case["restart"])
        few = [t.table(t.run(exe, HEADS[name] + "read_restart c.rst\nruntype md\nensemble nvt\ntemperature %s\nsteps 100\n"
                             % STARTS[name].split()[-1], work, k))[-1] for k in (1, 2)]
        t.check(name + ": 1 and 2 threads", max(abs(a - b) for a, b in zip(*few)), 1e-6)
        t.run(exe, text + "steps 1500\nrestart_every 700\nwrite_restart w.rst\n", work)
        t.run(exe, text + "steps 700\nwrite_restart h.rst\n", work)
        t.run(exe, HEADS[name] + "temperature %s\nrestart_every 700\nruntype md\nensemble nvt\nread_restart h.rst\nsteps 800\n"
              "write_restart c.rst\n" % STARTS[name].split()[-1], work)
        with open(os.path.join(work, "w.rst")) as f, open(os.path.join(work, "c.rst")) as g:
            t.check(name + ": continued run gives the same bits", int(f.read() != g.read()), 0)
    wrong = {"units lj must come first": "timestep 0.01\nunits lj\n",
             "cannot carry charges": "units lj\nlj_cutoff wca\ntypes\na 1 1 1 1\nend\natoms\na 0 0 0\nend\n",
             "fene bonds need lj_cutoff wca": HEADS["melt"] + "lj_cutoff cut\nbox 9\natoms polymer\n" +
             "".join("bead %g 0 0\n" % i for i in range(8)) + "end\n",
             "longer than it can be": HEADS["melt"] + "box 20\natoms polymer\n" +
             "".join("bead %g 0 0\n" % (1.6 * i) for i in range(8)) + "end\n",
             "npt needs thermostat rescaling": HEADS["melt"] + STARTS["melt"] + "ensemble npt\n"}
    for message, text in wrong.items():
        t.check("refused: " + message, int(message not in t.run(exe, text, work, expect=1)), 0)


def beads_lammps(exe, work):
    if not shutil.which("lmp"):
        print("SKIP no lmp")
        sys.exit(77)
    for name in HEADS:
        text = start(exe, work, name)
        compare(name + " against lmp", ours(exe, work, name, text), lammps_forces(work, name, text))


def mean(x):
    m = sum(x) / len(x)
    return [m, math.sqrt(sum((v - m) ** 2 for v in x) / (len(x) - 1) / len(x))]


def melt_ours(exe, work, steps):
    got = []
    for seed in range(1, SEEDS + 1):
        out = t.run(exe, MELT + "seed %d\nequilibration_steps %d\nequilibration_ensemble nvt\nsteps %d\n" % (seed, steps // 5, steps),
                    work, 2)
        got.append([float(t.value(out, k)[-2]) for k in ("bond length", "mean square end to end distance",
                                                         "mean square radius of gyration")] +
                   [float(t.value(out, "pressure     eps/sig3")[0])])
    return [mean(c) for c in zip(*got)]


def melt_lammps(work, steps):
    import lammps_beads as b
    got = []
    for seed in range(1, SEEDS + 1):
        edge, x = b.melt(32, 16, 0.85, seed)
        with open(os.path.join(work, "data"), "w") as f:
            f.write("\n".join(b.data(32, 16, edge, x)) + "\n")
        before, after = b.commands(1, 0.005, steps, 2, 100 * seed, 200, 200)
        after[-1:] = ["run %d" % (steps // 5), "undump trajectory", "print START",
                      "dump trajectory all custom 200 lammps.lammpstrj id mol type xu yu zu",
                      "dump_modify trajectory sort id format float %.5f", after[-1]]
        out = lammps(work, before + ["read_data data"] + after).split("\nSTART\n")[-1]
        press = [float(w[6]) for w in map(str.split, out.splitlines()) if len(w) == 21 and w[0].isdigit()]
        bond = end = gyr = n = 0
        with open(os.path.join(work, "lammps.lammpstrj")) as f:
            for frame in f.read().split("ITEM: TIMESTEP")[1:]:
                r = [[float(v) for v in q.split()[3:6]] for q in frame.split("zu\n")[1].splitlines()]
                for c in range(0, len(r), 16):
                    q = r[c:c + 16]
                    bond += sum(math.dist(u, v) for u, v in zip(q, q[1:])) / 15
                    end += math.dist(q[0], q[-1]) ** 2
                    mid = [sum(p) / 16 for p in zip(*q)]
                    gyr += sum(math.dist(u, mid) ** 2 for u in q) / 16
                    n += 1
        got.append([bond / n, end / n, gyr / n, sum(press) / len(press)])
    return [mean(c) for c in zip(*got)]


def beads_melt(exe, work):
    with open(REFERENCE) as f:
        stored = json.load(f)["averages"]
    now = melt_ours(exe, work, 100000)
    for name, (a, da), (b, db) in zip(("bond length", "end to end distance squared", "radius of gyration squared", "pressure"),
                                      now, stored):
        print("     %-28s %9.5f +- %.5f, LAMMPS %9.5f +- %.5f" % (name, a, da, b, db))
        # Errors from four runs each are themselves uncertain; a floor of 0.05 %.
        t.check(name + ", standard errors apart", abs(a - b) / math.hypot(da, db, 5e-4 * b), 4.5)


def sheet(exe, work, more=""):
    """98 lipids laid as a bilayer across z, after 100 tau: the order of the
    lipids along z (1 all along it, 0 none), the lipids that still point outward
    from their side, and the root mean square height of the tails."""
    n, a = 7, 1.1
    rows = []
    for side in (1, -1):
        for i in range(n * n):
            x, y = a * (i // n + 0.25 * side), a * (i % n + 0.25 * side)
            rows += ["%s %.3f %.3f %.3f" % (k, x, y, 8 + side * z) for k, z in (("head", 2.45), ("tail", 1.5), ("tail", 0.5))]
    t.run(exe, "model cooke-lipid\n%sbox %g %g 16\natoms lipid\n%s\nend\nruntype md\nensemble nvt\ntemperature 1.1\nseed 3\n"
          "steps 10000\nwrite_restart b.rst\n" % (more, n * a, n * a, "\n".join(rows)), work, 2)
    box, x, _ = t.restart_atoms(os.path.join(work, "b.rst"))
    near = lambda d, w: d - w * round(d / w)
    order = kept = 0
    for i in range(0, len(x), 3):
        d = [near(p - q, w) for p, q, w in zip(x[i], x[i + 2], box)]
        order += (3 * d[2] ** 2 / sum(v * v for v in d) - 1) / 2
        kept += d[2] * (1 if i < len(x) // 2 else -1) > 0
    angle = [2 * math.pi * r[2] / box[2] for i, r in enumerate(x) if i % 3]
    mid = math.atan2(sum(map(math.sin, angle)), sum(map(math.cos, angle))) * box[2] / (2 * math.pi)
    height = [near(r[2] - mid, box[2]) for i, r in enumerate(x) if i % 3]
    return order / (len(x) // 3), kept / (len(x) // 3), math.sqrt(sum(h * h for h in height) / len(height))


def beads_sheet(exe, work):
    order, kept, height = sheet(exe, work)
    print("     order %.2f, on their side %.2f, height %.2f" % (order, kept, height))
    t.check("bilayer: order missing to 1", 1 - order, 0.4)
    t.check("bilayer: lipids that turned over", 1 - kept, 0.05)
    t.check("bilayer: height of the tails, sigma", height, 1.6)
    order, kept, height = sheet(exe, work, "attraction tail tail 0 1.6\n")
    print("     without attraction: order %.2f, on their side %.2f, height %.2f" % (order, kept, height))
    t.check("without attraction: no order", order, 0.3)
    t.check("without attraction: the sheet is gone", int(height < 2.5), 0)


def reference(exe, work):
    data = {}
    for name in HEADS:
        text = start(exe, work, name)
        data[name] = dict(lammps_forces(work, name, text), restart=text)
    data["averages"] = melt_lammps(work, 200000)
    with open(REFERENCE, "w") as f:
        json.dump(data, f, indent=0)
        f.write("\n")


if __name__ == "__main__":
    kinds = {"beads": beads, "beads_melt": beads_melt, "beads_sheet": beads_sheet, "beads_lammps": beads_lammps, "reference": reference}
    if len(sys.argv) < 3 or sys.argv[2] not in kinds:
        sys.exit(__doc__)
    with tempfile.TemporaryDirectory() as tmp:
        kinds[sys.argv[2]](os.path.abspath(sys.argv[1]), tmp)
    print("%d failure(s)" % t.failures)
    sys.exit(t.failures != 0)
