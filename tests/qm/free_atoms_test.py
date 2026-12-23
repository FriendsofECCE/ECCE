#!/usr/bin/env python3
"""Open-shell atoms converge, to one energy, whatever the number of threads (#797).

    free_atoms_test.py ECCE-QM-EXE [WORKDIR]

These stopped at 150 cycles or not, depending on rounding, or ended in an
excited configuration.  The energies are the lowest of all valence occupations.
"""
import os, subprocess, sys, tempfile

# atom, multiplicity, method, basis, energy, configuration
CASES = [
    ("O", 3, "rob3lyp", "aug-cc-pVTZ", None, "1s2 2s2 2p4"),
    ("O", 3, "ropbe", "def2-SVP", -74.912851, "1s2 2s2 2p4"),
    ("Ti", 3, "rob3lyp", "def2-SVP", -849.169776, "1s2 2s2 2p6 3s2 3p6 3d2 4s2"),
    ("V", 4, "rohf", "def2-SVP", -942.748089, "1s2 2s2 2p6 3s2 3p6 3d3 4s2"),
    ("Fe", 5, "ub3lyp", "def2-SVP", -1263.416716, "1s2 2s2 2p6 3s2 3p6 3d6 4s2"),
    ("Co", 4, "uhf", "def2-SVP", -1381.211033, "1s2 2s2 2p6 3s2 3p6 3d7 4s2"),
    ("Ni", 3, "upbe", "def2-SVP", -1507.788848, None),
    ("Ni", 3, "ropbe", "def2-SVP", -1507.788168, None),   # 4s-3d mixed; was thread dependent
    ("Co", 4, "upbe", "def2-SVP", -1382.262654, None),    # these three: threefold axis
    ("Ti", 3, "upbe", "def2-SVP", -848.991210, None),
    ("Fe", 5, "ropbe", "def2-SVP", -1263.223613, None),
]


def main():
    exe = sys.argv[1]
    work = sys.argv[2] if len(sys.argv) > 2 else tempfile.mkdtemp(prefix="free_atoms_")
    os.makedirs(work, exist_ok=True)
    fails = 0
    for atom, mult, method, basis, ref, conf in CASES:
        energies, bad = [], []
        for threads in (1, 3):
            path = os.path.join(work, "%s_%s_%d" % (atom, method, threads))
            with open(path + ".qm", "w") as f:
                f.write("charge 0\nmultiplicity %d\nmethod %s\nbasis %s\nruntype energy\ngeometry\n %s 0 0 0\nend\n"
                        % (mult, method, basis, atom))
            subprocess.run([exe, "-o", path + ".qmout", path + ".qm"], stderr=subprocess.DEVNULL,
                           env=dict(os.environ, OMP_NUM_THREADS=str(threads)))
            key, last = {}, ""
            for line in open(path + ".qmout"):
                w = line.split(None, 1)
                if line.startswith("progress scf"):
                    last = line
                elif len(w) == 2:
                    key.setdefault(w[0], w[1].strip())
            if key.get("converged") != "yes" or "converged=yes" not in last:
                bad.append("not converged with %d threads" % threads)
            if conf and key.get("atom_configuration") != conf:
                bad.append("configuration %s" % key.get("atom_configuration"))
            energies.append(float(key.get("energy_total", "nan")))
        if not abs(energies[0] - energies[1]) < 1e-7:
            bad.append("thread counts differ by %.1e Eh" % (energies[0] - energies[1]))
        if ref is not None and not abs(energies[0] - ref) < 2e-6:
            bad.append("expected %.6f" % ref)
        fails += bool(bad)
        print("%-4s %-2s %-7s %-11s %.8f  %s" % ("FAIL" if bad else "ok", atom, method, basis, energies[0], "; ".join(bad)), flush=True)
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
