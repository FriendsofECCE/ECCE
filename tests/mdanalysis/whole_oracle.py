#!/usr/bin/env python3
"""Radius of gyration and RMSD of a protein of five chains without gmx (#1146).

A stack of short chains along z is made here, so its true places are known, and
written with every atom put back into the box.  ecce-gmxanalysis runs with a
PATH that has no gmx.  Checked: the stack at rest; its first chain pulled to 0.8
of the box, followed and not folded back; a run that starts at 0.49 of the box,
where only the pull groups tell on which side the chain is.  Where gmx is
installed also against gmx gyrate and gmx rms after trjconv -pbc cluster and
-pbc nojump.

  whole_oracle.py <mdanalysis>
"""
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile

try:
    import numpy as np
except ImportError:
    print("SKIP: numpy is not installed")
    sys.exit(77)

HERE = os.path.dirname(os.path.abspath(__file__))
CLI = os.path.join(os.path.dirname(os.path.dirname(HERE)), "scripts", "ecce_gmxanalysis.py")
BOX = np.array([3.0, 3.2, 6.0])
CHAINS, LONG, STEP = 5, 14, 0.48
MASS = np.tile([14.0, 12.0], CHAINS * LONG // 2)
failed = 0


def check(ok, what):
    global failed
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    failed += not ok


def topology(path):
    t = ["[ defaults ]", "1 2 no 1.0 1.0", "[ atomtypes ]",
         "NT 7 14.0 0.0 A 0.3 0.1", "CT 6 12.0 0.0 A 0.3 0.1"]
    for c in "ABCDE":
        t += ["[ moleculetype ]", "Protein_chain_%s 3" % c, "[ atoms ]"]
        t += ["%d %s %d ALA %s %d 0.0" % (i + 1, ("NT", "CT")[i % 2], i // 2 + 1, ("N", "CA")[i % 2], i + 1)
              for i in range(LONG)]
        t += ["[ bonds ]"] + ["%d %d 1 0.25 1000" % (i, i + 1) for i in range(1, LONG)]
    t += ["[ system ]", "stack", "[ molecules ]"] + ["Protein_chain_%s 1" % c for c in "ABCDE"]
    open(path, "w").write("\n".join(t) + "\n")


def stack(away, rng):
    """The true places: chains along x, stacked along z; chain A `away` nm from B."""
    x = np.zeros((CHAINS * LONG, 3))
    for c in range(CHAINS):
        for i in range(LONG):
            x[c * LONG + i] = (0.5 + 0.17 * i, 1.6 + 0.12 * (i % 2) + 0.1 * c, 0.4 + STEP * c)
    x[:LONG, 2] = 0.4 + STEP - away
    return x + rng.normal(0, 0.02, x.shape)


def write_trr(path, frames):
    with open(path, "wb") as h:
        for n, x in enumerate(frames):
            x = x - BOX * np.floor(x / BOX)
            h.write(struct.pack(">3i", 1993, 13, 12) + b"GMX_trn_file")
            h.write(struct.pack(">13i", 0, 0, 36, 0, 0, 0, 0, 12 * len(x), 0, 0, len(x), n, 0))
            h.write(struct.pack(">2f", n, 0) + np.diag(BOX).astype(">f4").tobytes() + x.astype(">f4").tobytes())


def gyration(x):
    d = (x - np.average(x, axis=0, weights=MASS)) ** 2
    s = np.average(d, axis=0, weights=MASS)
    return [s.sum() ** 0.5] + [(s.sum() - s[k]) ** 0.5 for k in range(3)]


def rmsd(x, ref):
    a, b = (v - np.average(v, axis=0, weights=MASS) for v in (x, ref))
    u, _, vt = np.linalg.svd((a * MASS[:, None]).T @ b)
    u[:, 2] *= np.sign(np.linalg.det(u @ vt))
    return np.average(((a @ u @ vt - b) ** 2).sum(1), weights=MASS) ** 0.5


def ours(calc, what, env):
    r = subprocess.run([sys.executable, CLI, calc, what, "--group", "protein", "--json"],
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)
    out = json.loads(r.stdout or b"{}")
    if "series" not in out:
        print("     " + str(out.get("error", r.stderr.decode()[-300:])))
        return None
    return np.array([s["values"] for s in out["series"]])


def compare(name, calc, frames, env):
    g, r = ours(calc, "gyrate", env), ours(calc, "rms", env)
    truth = np.array([gyration(x) for x in frames]).T
    check(g is not None and abs(g - truth).max() < 1e-4, name + ": radius of gyration")
    truth = [rmsd(x, frames[0]) for x in frames]
    check(r is not None and abs(r[0] - truth).max() < 1e-4, name + ": RMSD")
    return g, r


def xvg(path):
    return np.array([[float(v) for v in l.split()] for l in open(path) if l[0] not in "#@"]).T


def against_gmx(name, calc, how, g, r):
    def gmx(*args, say="0\n0\n"):
        p = subprocess.run(["gmx"] + list(args), cwd=calc, input=say.encode(),
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if p.returncode:
            raise RuntimeError(p.stderr.decode("utf-8", "replace")[-400:])
    shutil.copy(os.path.join(calc, "traj.xtc"), os.path.join(calc, "t.trr"))
    open(os.path.join(calc, "s.mdp"), "w").write("integrator = steep\n")
    gmx("editconf", "-f", "start.gro", "-o", "in.gro")
    gmx("grompp", "-f", "s.mdp", "-c", "in.gro", "-p", "ecce_pp.top", "-o", "t.tpr", "-po", "po.txt", "-maxwarn", "9")
    gmx("trjconv", "-s", "t.tpr", "-f", "t.trr", "-pbc", how, "-o", "f.trr")
    # gmx gyrate folds distances beyond half the box: a wide box keeps them.
    gmx("trjconv", "-s", "t.tpr", "-f", "f.trr", "-box", "40", "40", "40", "-o", "w.trr")
    gmx("gyrate", "-s", "t.tpr", "-f", "w.trr", "-sel", "System", "-o", "g.xvg")
    gmx("rms", "-s", "t.tpr", "-f", "w.trr", "-nopbc", "-o", "r.xvg")
    check(abs(xvg(os.path.join(calc, "g.xvg"))[1:5] - g).max() < 1e-3, name + ": as gmx gyrate after -pbc " + how)
    check(abs(xvg(os.path.join(calc, "r.xvg"))[1] - r[0]).max() < 1e-3, name + ": as gmx rms after -pbc " + how)


def write_gro(path, x):
    with open(path, "w") as h:
        h.write("start\n%d\n" % len(x))
        for i, p in enumerate(x):
            h.write("%5d%-5s%5s%5d%10.5f%10.5f%10.5f\n" % (i // 2 + 1, "ALA", ("N", "CA")[i % 2], i + 1, *p))
        h.write("%.5f %.5f %.5f\n" % tuple(BOX))


def main(program):
    rng = np.random.default_rng(1146)
    work = tempfile.mkdtemp(prefix="whole-")
    os.mkdir(os.path.join(work, "nothing"))
    env = dict(os.environ, PATH=os.path.join(work, "nothing"), ECCE_MDANALYSIS=os.path.abspath(program))
    env.pop("GMXBIN", None)
    pull = ("; ecce-group Rest = mol:Protein_chain_B\n; ecce-group Off = mol:Protein_chain_A\npull = yes\n"
            "pull-group1-name = %s\npull-group2-name = %s\npull-coord1-groups = 1 2\n")
    try:
        def calc(name, frames, mdp=None):
            d = os.path.join(work, name)
            os.mkdir(d)
            topology(os.path.join(d, "ecce_pp.top"))
            write_trr(os.path.join(d, "traj.xtc"), frames)
            write_gro(os.path.join(d, "start.gro"), frames[0])
            if mdp:
                open(os.path.join(d, "gromacs.mdp"), "w").write(mdp)
            return d
        drift = np.array([0.11, -0.2, 0.37])
        rest = [stack(STEP, rng) + n * drift for n in range(12)]
        off = [stack(a * BOX[2], rng) for a in np.linspace(STEP / BOX[2], 0.8, 15)]
        far = [stack(a * BOX[2], rng) for a in (0.485, 0.49, 0.48)]
        d1, d2 = calc("rest", rest), calc("off", off)
        a = compare("five chains", d1, rest, env)
        b = compare("a chain pulled to 0.8 of the box", d2, off, env)
        for n, pair in enumerate((("Rest", "Off"), ("Off", "Rest"))):
            compare("a start at 0.49 of the box, %s first" % pair[0],
                    calc("far%d" % n, far, pull % pair), far, env)
        # What still needs gmx is said beforehand, and in plain words when asked for.
        for n in ("ener.edr", "topol.tpr"):
            open(os.path.join(d1, n), "w").write("x")

        def says(*args):
            r = subprocess.run([sys.executable, CLI, d1] + list(args) + ["--json"], env=env, stdout=subprocess.PIPE)
            return json.loads(r.stdout)
        got = says("groups")
        check(got["groups"]["protein"] == CHAINS * LONG and len(got["groups"]["molecules"]) == CHAINS,
              "the protein and its chains are listed")
        check(sorted(got.get("needs_gmx", {})) == ["density:charge", "energy", "viscosity"],
              "groups tells what needs gmx: %s" % sorted(got.get("needs_gmx", {})))
        for args in (("energy",), ("viscosity",), ("density", "--group", "protein", "--dens", "charge")):
            check("not installed on this computer" in says(*args).get("error", ""), " ".join(args) + ": says why not")
        os.rename(os.path.join(d1, "ecce_pp.top"), os.path.join(d1, "kept"))
        check("rms" in says("groups").get("needs_gmx", {}), "without ecce_pp.top RMSD needs gmx too")
        os.rename(os.path.join(d1, "kept"), os.path.join(d1, "ecce_pp.top"))
        if shutil.which("gmx") and all(v is not None for v in a + b):
            against_gmx("five chains", d1, "cluster", *a)
            against_gmx("a chain pulled to 0.8 of the box", d2, "nojump", *b)
        else:
            print("     gmx is not installed: not compared with it")
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1]))
