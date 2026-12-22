#!/usr/bin/env python3
"""Long check of rigid water in ecce-md; not a ctest.

usage: validate_water.py ECCE-MD gromacs [NS]     the reference with gmx (4 ns), writes water_reference.json
       validate_water.py ECCE-MD ecce [NS [DT]]   NPT of 500 SPC/E at 300 K, 1 bar (1 ns, 0.002 ps) against it and
                                                  against the literature
       validate_water.py ECCE-MD steps            translation and rotation at 0.5, 1 and 2 fs
OMP_NUM_THREADS sets the threads (default 4).
"""
import json
import os
import subprocess
import sys
import tempfile

import run_tests as t

REFERENCE = os.path.join(t.HERE, "water_reference.json")
# Sega and Dellago, arXiv:1612.03296, Table 1:
# SPC/E at 300 K with the whole dispersion, coexisting with its vapour.  From
# there to 1 bar adds 0.05 kg/m^3.
LITERATURE = (0.9968, 0.0002)
# Paschek, arXiv:cond-mat/0312252, Table II: 500 SPC/E at 300 K and 1 bar, 2 fs.
ENERGY = (-46.576, 0.001)
THREADS = int(os.environ.get("OMP_NUM_THREADS", 4))
N, EDGE, T, CUT = 500, 2.465, 300.0, 0.9


def gromacs(work, ns, dt=0.002):
    def gmx(*args, stdin=None):
        p = subprocess.run(("gmx",) + args, cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, input=stdin,
                           universal_newlines=True)
        if p.returncode:
            sys.exit("FAIL gmx %s\n%s" % (args[0], p.stdout[-2000:]))
    with open(os.path.join(work, "topol.top"), "w") as f:
        f.write('#include "oplsaa.ff/forcefield.itp"\n#include "oplsaa.ff/spce.itp"\n[ system ]\nwater\n[ molecules ]\n')
    gmx("solvate", "-cs", "spc216.gro", "-box", "2.55", "2.55", "2.55", "-maxsol", str(N), "-p", "topol.top",
        "-o", "c.gro")
    # solvate places fewer than asked for, without an error, when the box is small.
    with open(os.path.join(work, "c.gro")) as f:
        placed = int(f.read().splitlines()[1]) // 3
    if placed != N:
        sys.exit("FAIL gmx solvate placed %d of %d molecules" % (placed, N))
    common = ("cutoff-scheme=Verlet\nnstlist=10\nverlet-buffer-tolerance=0.001\nrcoulomb=%g\nrvdw=%g\ncoulombtype=PME\n"
              "fourierspacing=0.1\nvdw-modifier=None\nDispCorr=EnerPres\n" % (CUT, CUT))
    with open(os.path.join(work, "em.mdp"), "w") as f:
        f.write("integrator=steep\nnsteps=500\n" + common)
    with open(os.path.join(work, "md.mdp"), "w") as f:
        f.write("integrator=md\ndt=%g\nnsteps=%d\nnstenergy=50\nnstcalcenergy=10\ntcoupl=v-rescale\ntc-grps=System\ntau-t=0.1\n"
                "ref-t=%g\npcoupl=C-rescale\ntau-p=1\ncompressibility=4.5e-5\nref-p=1\ngen-vel=yes\ngen-temp=%g\n%s"
                % (dt, round((ns * 1000 + 100) / dt), T, T, common))
    run = ("-ntmpi", "1", "-ntomp", str(THREADS), "-nb", "cpu")
    gmx("grompp", "-f", "em.mdp", "-c", "c.gro", "-p", "topol.top", "-o", "em.tpr", "-maxwarn", "2")
    gmx("mdrun", "-deffnm", "em", *run)
    gmx("grompp", "-f", "md.mdp", "-c", "em.gro", "-p", "topol.top", "-o", "md.tpr", "-maxwarn", "2")
    gmx("mdrun", "-deffnm", "md", *run)
    gmx("energy", "-f", "md.edr", "-b", "100", "-o", "e.xvg", stdin="Potential\nPressure\nDensity\n\n")
    with open(os.path.join(work, "e.xvg")) as f:
        lines = f.read().splitlines()
    names = [r.split('"')[1] for r in lines if r.startswith("@ s") and "legend" in r]
    rows = [dict(zip(names, map(float, r.split()[1:]))) for r in lines if r[:1] not in "@#"]
    return {"system": "500 SPC/E, 300 K, 1 bar, 0.9 nm with dispersion correction, PME, GROMACS, %g ns at %g fs" % (ns, 1000 * dt),
            "potential": t.block([r["Potential"] / N for r in rows]), "pressure": t.block([r["Pressure"] for r in rows]),
            "density": t.block([r["Density"] / 1000 for r in rows])}


def start(exe, work):
    t.run(exe, "runtype md\nensemble nvt\ntemperature %g\ntimestep 0.001\nsteps 20000\nminimize_first yes\nmodel spce\n"
          "cutoff %g\nbox %g\nfill water %d\nwrite_restart w.rst\n" % (T, CUT, EDGE, N), work, THREADS)


def density(exe, work, ns, dt):
    start(exe, work)
    out = t.run(exe, "runtype md\nensemble npt\ntemperature %g\npressure 1\ntimestep %g\nsteps %d\nthermo_every 50\nmodel spce\n"
                "lj_cutoff tail\ncutoff %g\nread_restart w.rst\n" % (T, dt, round((ns * 1000 + 50) / dt), CUT), work, THREADS)
    rows = [r for r in t.table(out) if r[1] > 70]
    print(out[out.index("\nAverages"):out.index("\nFinal")])
    print(out.splitlines()[-2])
    d = t.block([r[11] for r in rows])
    t.agree("density against the literature, g/cm^3", d, LITERATURE, 0.002)
    p = t.block([r[8] for r in rows])
    print("     mean pressure %.1f +- %.1f bar" % p)
    t.check("  deviation from 1 bar in standard errors", abs(p[0] - 1) / p[1], 4)
    e = t.block([r[3] / N for r in rows])
    print("     potential energy %.3f +- %.3f kJ/mol per molecule, literature %.3f +- %.3f" % (e + ENERGY))
    if os.path.exists(REFERENCE):
        with open(REFERENCE) as f:
            ref = json.load(f)
        t.agree("density against GROMACS", d, ref["density"], 0.002)
        t.agree("potential energy, kJ/mol per molecule", e, ref["potential"], 0.002)


def main():
    exe, what = os.path.abspath(sys.argv[1]), sys.argv[2]
    ns = float(sys.argv[3]) if len(sys.argv) > 3 else 4.0 if what == "gromacs" else 1.0
    with tempfile.TemporaryDirectory() as work:
        if what == "gromacs":
            result = gromacs(work, ns)
            print(result)
            with open(REFERENCE, "w") as f:
                json.dump(result, f, indent=1)
                f.write("\n")
            return
        if what == "ecce":
            density(exe, work, ns, float(sys.argv[4]) if len(sys.argv) > 4 else 0.002)
        else:
            start(exe, work)
            for dt in (0.0005, 0.001, 0.002):
                c, i = t.split_temperature(exe, work, "w.rst", 40, round(10 / dt), "timestep %g\n" % dt, THREADS)
                print("%g fs, 400 ps: centres %.2f +- %.2f K, rotation %.2f +- %.2f K" % ((1000 * dt,) + c + i), flush=True)
    print("%d failure(s)" % t.failures)
    sys.exit(t.failures != 0)


if __name__ == "__main__":
    if len(sys.argv) < 3 or sys.argv[2] not in ("gromacs", "ecce", "steps"):
        sys.exit(__doc__)
    main()
