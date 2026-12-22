#!/usr/bin/env python3
"""Long check of the ensembles of ecce-md; not a ctest (15 minutes on 4 cores).

usage: validate_ensembles.py ECCE-MD lammps   reference runs with lmp (Nose-Hoover chain, 4 ns at each
                                              density), writes ensemble_reference.json
       validate_ensembles.py ECCE-MD ecce     NVT at every density and NPT at two pressures against them
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile

import run_tests as t

DENSITIES = (18, 19, 20, 21, 22)     # atoms per nm^3


def lammps(density, work, ns=4.0):
    box, xyz = t.fcc(t.FLUID_N, density)
    with open(os.path.join(work, "data"), "w") as f:
        f.write("argon\n\n%d atoms\n1 atom types\n" % len(xyz))
        for a in "xyz":
            f.write("0 %.15g %slo %shi\n" % (box, a, a))
        f.write("\nMasses\n\n1 39.948\n\nAtoms\n\n")
        f.write("".join("%d 1 %.15g %.15g %.15g\n" % ((i + 1,) + tuple(x)) for i, x in enumerate(xyz)))
    kt = t.BOLTZMANN * t.FLUID_T
    with open(os.path.join(work, "in.lmp"), "w") as f:
        # Reduced units with kJ/mol, nm and u: the time unit is then 1 ps.
        f.write("units lj\natom_style atomic\nread_data data\npair_style lj/cut %g\npair_modify shift yes\n"
                "pair_coeff 1 1 0.99607 0.3405\nneighbor 0.1 bin\ntimestep %g\n"
                "velocity all create %.15g 4711 mom yes dist gaussian\nfix 1 all nvt temp %.15g %.15g 0.3\n"
                "thermo_style custom step ke pe press\nthermo_modify norm no format float %%.12g\nrun %d\n"
                'thermo 5\nprint "BEGIN"\nrun %d\nprint "END"\n'
                % (t.FLUID_CUT, t.FLUID_DT, 2 * kt, kt, kt, round(50 / t.FLUID_DT), round(1000 * ns / t.FLUID_DT)))
    p = subprocess.run(["mpirun", "-np", "4", shutil.which("lmp"), "-in", "in.lmp", "-log", "none"] if shutil.which("mpirun")
                       else ["lmp", "-in", "in.lmp", "-log", "none"], cwd=work, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, universal_newlines=True, env=dict(os.environ, OMP_NUM_THREADS="1"))
    if p.returncode or "\nEND" not in p.stdout:
        sys.exit("FAIL lmp:\n" + p.stdout[-2000:])
    rows = []
    for line in p.stdout.split("\nBEGIN")[1].split("\nEND")[0].splitlines():
        w = line.split()
        if len(w) == 4 and w[0].isdigit():
            rows.append([float(x) for x in w])
    k, u, pr = (t.block([r[c] * f for r in rows], 40) for c, f in ((1, 1), (2, 1), (3, t.BAR)))
    print("     LAMMPS, %g/nm^3: kinetic %.3f +- %.3f, potential %.3f +- %.3f kJ/mol, pressure %.2f +- %.2f bar"
          % ((density,) + k + u + pr), flush=True)
    return {"density": density, "kinetic": k, "potential": u, "pressure": pr}


def main():
    exe, what = os.path.abspath(sys.argv[1]), sys.argv[2]
    with tempfile.TemporaryDirectory() as work:
        if what == "lammps":
            with open(t.ENSEMBLES, "w") as f:
                json.dump({"system": "500 Ar, 120 K, sigma 0.3405 nm, epsilon 0.99607 kJ/mol, shifted at 0.85 nm, 4 fs, 4 ns",
                           "points": [lammps(d, work) for d in DENSITIES]}, f, indent=1)
                f.write("\n")
            return
        stored = t.ensembles()
        for i, point in enumerate(stored["points"]):
            print("NVT, %g/nm^3, 2 ns" % point["density"], flush=True)
            t.compare_nvt(t.fluid(exe, work, point["density"], 2000, "seed %d\n" % (100 + i)), point, 0.015)
        for i, d in enumerate((19, 21)):
            p0 = round([p for p in stored["points"] if p["density"] == d][0]["pressure"][0])
            print("NPT, %g bar, 4 ns" % p0, flush=True)
            t.compare_npt(t.fluid(exe, work, 20, 4000, "seed %d\n" % (200 + i) + t.NPT % p0), stored, p0, 0.015)
    print("%d failure(s)" % t.failures)
    sys.exit(t.failures != 0)


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[2] not in ("lammps", "ecce"):
        sys.exit(__doc__)
    main()
