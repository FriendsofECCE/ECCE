#!/usr/bin/env python3
"""Effective core potentials in ecce-qm (#1197).

    ecp_test.py ECCE_QM_EXE BASIS_DIR [--all]

1. energies with def2-SVP and its ECP against ORCA (README.md), within 1e-5 Eh;
   --all adds the slower molecules;
2. an input with basis_data and an ecp block gives the energy of the library's
   set to 1e-9 Eh, also as the editor's basis writer makes them; without the
   ecp block it is refused;
3. the analytic gradient (HF, B3LYP) against five-point differences of the
   energy, and no net force on the molecule; --all adds CH3I;
4. runs that need second derivatives are refused before they start;
5. potentials with r^-2 and r^-1 terms (LANL2DZ) agree with ORCA, and the
   energy does not depend on how the molecule is turned.
"""
import os, re, subprocess, sys, tempfile

# molecule: multiplicity, atoms (angstrom), ORCA energies in hartree, slow
CASES = {
    "xe": (1, "Xe 0 0 0", {"hf": -328.298393675531, "b3lyp": -329.368109787972}, False),
    "i": (2, "I 0 0 0", {"hf": -296.649606475558, "b3lyp": -297.674217137293}, False),
    "hi": (1, "I 0 0 0\nH 0 0 1.609", {"hf": -297.231531663264, "b3lyp": -298.294835483009}, False),
    "agh": (1, "Ag 0 0 0\nH 0 0 1.618", {"hf": -146.624342584448, "b3lyp": -147.504842579810}, False),
    "i2": (1, "I 0 0 0\nI 0 0 2.666", {"hf": -593.316181878783, "b3lyp": -595.411736681615}, False),
    "xe-ne": (1, "Xe 0 0 0\nNe 0 0 12.0", {"hf": -456.674800485392, "b3lyp": -458.132843922726}, False),
    "ptcl2": (1, "Pt 0 0 0\nCl 0 0 2.15\nCl 2.15 0 0", {"hf": -1037.119993928136, "b3lyp": -1039.319591451481}, True),
    "ch3i": (1, "C 0 0 0\nI 0.1 0.2 2.13\nH 1.03 0 -0.34\nH -0.52 0.89 -0.34\nH -0.52 -0.89 -0.34",
             {"hf": -336.231789129833, "b3lyp": -337.545758412849}, True),
}
TOL = 1e-5
# Two atoms far apart cost the 99 x 590 grid 2e-5 with or without a core
# potential (README.md); Hartree-Fock is the check of the far screening.
DFT_TOL = {("xe-ne", "b3lyp"): 3e-5}
BOHR = 0.529177210903
# molecule, basis, atoms, moved (atom, direction), slow
GRADIENTS = [
    ("HI", "def2-SVP", [["I", 0.0, 0.0, 0.0], ["H", 0.3, 0.5, 1.45]], [(1, 2)], False),
    ("AgH", "def2-SVP", [["Ag", 0.0, 0.0, 0.0], ["H", 0.4, 0.6, 1.45]], [(1, 2), (0, 0)], False),
    ("NaF", "LANL2DZ", [["Na", 0.0, 0.0, 0.0], ["F", 0.4, 0.9, 1.65]], [(1, 2)], False),
    ("CH3I", "def2-SVP", [["C", 0.0, 0.0, 0.0], ["I", 0.1, 0.2, 2.13], ["H", 1.03, 0.0, -0.34],
                          ["H", -0.52, 0.89, -0.34], ["H", -0.52, -0.89, -0.34]], [(0, 2), (1, 2), (2, 0)], True),
]
# Potentials with r^-2 and r^-1 terms beside an atom with steep functions:
# distance (angstrom), Hartree-Fock energy from ORCA with the same basis and
# potential given in its input.
LANL2DZ = [("Na", "F", 1.926, -99.672408229377), ("Mg", "O", 1.749, -75.516841053331),
           ("I", "F", 1.91, -110.553297145920), ("Ag", "Cl", 2.28, -159.644102244118)]
bad = []


def check(ok, text):
    print(("ok   " if ok else "FAIL ") + text)
    if not ok:
        bad.append(text)


def run(geom, method="hf", mult=1, basis="def2-SVP", runtype="energy", extra="", library=None):
    d = tempfile.mkdtemp(prefix="ecp_", dir=TMP)
    inp, out = os.path.join(d, "a.qm"), os.path.join(d, "a.qmout")
    with open(inp, "w") as f:
        f.write("charge 0\nmultiplicity %d\nmethod %s\nbasis %s\nruntype %s\nconv_energy 1e-10\nconv_grad 1e-7\n%sgeometry\n%s\nend\n"
                % (mult, method, basis, runtype, extra, geom))
    p = subprocess.run([EXE, "--basis-dir", library or BDIR, "-o", out, inp], capture_output=True, text=True,
                       env=dict(os.environ, OMP_NUM_THREADS="2"))
    return p, open(out).read() if os.path.exists(out) else ""


def energy(p, out):
    m = re.search(r"^energy_total\s+(\S+)", out, re.M)
    if not m:
        print(p.stderr.strip()[:300])
    return float(m.group(1)) if m else float("nan")


def gradient(out):
    rows = re.search(r"^begin gradient[^\n]*\n(.*?)^end gradient", out, re.M | re.S).group(1)
    return [[float(x) for x in l.split()[-3:]] for l in rows.splitlines()]


def library_blocks(el):
    """basis_data and ecp blocks for one element from the library's files."""
    def part(name):
        t = open(os.path.join(BDIR, name)).read()
        return re.search(r"^atom=%s\b[^\n]*\n(.*?)(?=^atom=|\Z)" % el, t, re.M | re.S)
    b = ["basis_data"]
    for l in part("def2-svp.BAS").group(1).splitlines():
        m = re.match(r"contraction shell=(\w)", l)
        b.append("shell %s %s" % (el, m.group(1)) if m else l)
    m = part("DEF2_ECP.POT")
    head = re.search(r"ncore=(\d+) lmax=(\d+)", m.group(0))
    e = ["ecp", "core %s %s" % (el, head.group(1))]
    for l in m.group(1).splitlines():
        k = re.match(r"ecp_potential%l=(\d+)", l)
        e.append("potential " + ("local" if k.group(1) == head.group(2) else "spdfg"[int(k.group(1))]) if k else l)
    return "\n".join(b) + "\nend\n", "\n".join(e) + "\nend\n"


def main():
    for name, (mult, geom, ref, slow) in CASES.items():
        if slow and "--all" not in sys.argv:
            continue
        for method, want in ref.items():
            e = energy(*run(geom, ("u" if mult > 1 else "") + method, mult))
            check(abs(e - want) < DFT_TOL.get((name, method), TOL), "%s %s: %.9f, ORCA %.9f, difference %.1e" % (name, method, e, want, e - want))

    geom = CASES["xe"][1]
    lib = energy(*run(geom))
    basis, ecp = library_blocks("Xe")
    e = energy(*run(geom, extra=basis + ecp))
    check(abs(e - lib) < 1e-9, "ecp block against the library: difference %.1e" % (e - lib))
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
    with open(os.path.join(repo, "tests/basis/fixtures/ch3i_def2.gbs")) as stored:
        deck = subprocess.run([sys.executable, os.path.join(repo, "scripts/parsers/std2ECCEQM")], stdin=stored,
                              capture_output=True, text=True).stdout
    e = energy(*run(CASES["hi"][1], extra=deck))
    check(abs(e - CASES["hi"][2]["hf"]) < TOL, "HI with the blocks the Calculation Editor writes: difference %.1e" %
          (e - CASES["hi"][2]["hf"]))
    p, out = run(geom, extra=basis)
    check(p.returncode != 0 and "needs an effective core potential for Xe" in p.stderr, "basis_data without its ecp block is refused")

    text = lambda a: "\n".join("%s %.10f %.10f %.10f" % tuple(x) for x in a)
    for name, basis, atoms, moves, slow in GRADIENTS:
        if slow and "--all" not in sys.argv:
            continue
        for method, tol in (("hf", 1e-6), ("b3lyp", 5e-6)):
            g = gradient(run(text(atoms), method, basis=basis, runtype="gradient")[1])
            net = max(abs(sum(row[c] for row in g)) for c in range(3))
            check(net < tol, "%s %s %s net force %.1e" % (name, basis, method, net))
            for atom, c in moves:
                h, es = 0.01, []
                for k in (-2, -1, 1, 2):
                    moved = [list(x) for x in atoms]
                    moved[atom][c + 1] += k * h * BOHR
                    es.append(energy(*run(text(moved), method, basis=basis)))
                num = (es[0] - 8 * es[1] + 8 * es[2] - es[3]) / (12 * h)
                check(abs(g[atom][c] - num) < tol, "%s %s %s gradient of %s along %s: %.8f, differences %.8f, off by %.1e"
                      % (name, basis, method, atoms[atom][0], "xyz"[c], g[atom][c], num, g[atom][c] - num))

    for rt in ("frequency", "ts"):
        p, out = run(CASES["hi"][1], runtype=rt)
        check(p.returncode != 0 and "not available with core potentials" in p.stderr, "runtype %s is refused" % rt)

    for x, y, d, ref in LANL2DZ:
        es = [energy(*run("%s 0 0 0\n%s %.12f %.12f %.12f" % (x, y, d * u[0], d * u[1], d * u[2]), basis="LANL2DZ"))
              for u in ((0, 0, 1), (0.6, 0, 0.8), (0.36, 0.48, 0.8))]
        check(max(es) - min(es) < 1e-8, "LANL2DZ %s%s turned: the energy moves by %.1e" % (x, y, max(es) - min(es)))
        check(abs(es[0] - ref) < 1e-6, "LANL2DZ %s%s: %.9f, ORCA %.9f, difference %.1e" % (x, y, es[0], ref, es[0] - ref))

    damaged = os.path.join(TMP, "damaged")
    os.makedirs(damaged)
    for f in os.listdir(BDIR):
        if f != "DEF2_ECP.POT":
            os.symlink(os.path.abspath(os.path.join(BDIR, f)), os.path.join(damaged, f))
    open(os.path.join(damaged, "DEF2_ECP.POT"), "w").close()
    p, out = run(CASES["hi"][1], library=damaged)
    check(p.returncode != 0 and "holds no potential" in p.stderr, "an empty potential file is refused")

    p, out = run("Pu 0 0 0", mult=7, basis="LANL2DZ")
    check(p.returncode != 0 and "element Pu is not supported" in p.stderr, "plutonium is not taken for phosphorus")
    a = energy(*run("P 0 0 0", mult=4, method="uhf", basis="LANL2DZ"))
    check(-7 < a < -6, "LANL2DZ phosphorus has its own potential: %.4f" % a)

    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    EXE, BDIR = os.path.abspath(sys.argv[1]), sys.argv[2]
    with tempfile.TemporaryDirectory(prefix="ecp_test_") as TMP:
        sys.exit(main())
