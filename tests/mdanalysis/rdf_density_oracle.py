#!/usr/bin/env python3
"""ecce-gmxanalysis rdf and density of GROMACS runs, made by ECCE's mdanalysis,
against `gmx rdf` and `gmx density` (#1484).

The frames are the stored ones of two General Chemistry examples: liquid argon
in its fixed box, and n-decane (32 atoms, so most near pairs are of the same
molecule) in a box that changes size from frame to frame and in a tilted one.
Written against gmx 2025.2.  Both programs count the same pairs, so g(r) and cn(r)
may differ by gmx's three printed decimals and by single pairs that lie on the
edge of a bin.  SKIPs (77) without gmx.

  rdf_density_oracle.py <mdanalysis> [--speed]     --speed also times 9600 atoms, 100 frames
"""
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
CLI = os.path.join(REPO, "scripts", "ecce_gmxanalysis.py")
EXAMPLES = os.path.join(REPO, "data", "client", "examples", "genchem", "gases-liquids-solids")
MDP = """integrator = md
nsteps = 0
cutoff-scheme = Verlet
coulombtype = Cut-off
rcoulomb = 1.0
rvdw = 1.0
pbc = %s
"""
KINDS = {"Ar": (18, 39.948), "C": (6, 12.011), "H": (1, 1.008)}
ROUNDING = 5.1e-4        # gmx rdf prints three decimals
DENSITY = 1e-4           # relative; gmx density keeps the box in single precision
failed = 0


def check(ok, what):
    global failed
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    failed += not ok


def stored(name):
    """Elements, frames in nm and the last box edge of an example."""
    folder = os.path.join(EXAMPLES, name, "1-dynamics")
    names, out = [], []
    for line in open(os.path.join(folder, "ecce-parse-traj.txt")):
        w = line.split()
        if line.startswith("ECCE-TRAJ frame"):
            out.append([])
        elif len(w) == 4 and w[0] in KINDS:
            out[-1].append([float(v) / 10 for v in w[1:]])
            if len(out) == 1:
                names.append(w[0])
    edge = float(open(os.path.join(folder, "confout.gro")).read().split()[-1])
    return names, out, edge


def gro(path, names, size, frames, boxes):
    with open(path, "w") as h:
        for k, (x, box) in enumerate(zip(frames, boxes)):
            h.write("run t= %.5f\n%5d\n" % (k, len(x)))
            for i, p in enumerate(x):
                h.write("%5d%-5s%5s%5d%8.3f%8.3f%8.3f\n" % (
                    (i // size + 1) % 100000, "MOL", names[i], (i + 1) % 100000, *p))
            h.write(" ".join("%.5f" % v for v in box) + "\n")


def topology(path, names, size, copies):
    with open(path, "w") as h:
        h.write("[ defaults ]\n1 2 no 1.0 1.0\n[ atomtypes ]\n")
        for n in sorted(set(names)):
            h.write("%s %d %g 0.0 A 0.0 0.0\n" % ((n,) + KINDS[n]))
        h.write("[ moleculetype ]\nMOL 0\n[ atoms ]\n")
        for i, n in enumerate(names[:size]):
            h.write("%d %s 1 MOL %s %d 0.0 %g\n" % (i + 1, n, n, i + 1, KINDS[n][1]))
        h.write("[ system ]\nx\n[ molecules ]\nMOL %d\n" % copies)


def columns(path):
    rows = [[float(v) for v in l.split()] for l in open(path) if l[0] not in "#@&"]
    return [list(c) for c in zip(*rows)]


def shells(r, bin):
    """Volume of each bin of g(r), whose centres are the r."""
    return [4 / 3 * math.pi * ((x + bin / 2) ** 3 - max(0.0, x - bin / 2) ** 3) for x in r]


class Case(object):
    def __init__(self, gmx, env, work, title, names, size, frames, boxes, pbc="xyz"):
        self.gmx, self.env, self.title, self.frames, self.boxes = gmx, env, title, frames, boxes
        self.dir = os.path.join(work, title.replace(" ", "-"))
        self.out = os.path.join(self.dir, "Outputs")
        self.names = names
        os.makedirs(self.out)
        gro(os.path.join(self.dir, "start.gro"), names, size, frames[:1], boxes[:1])
        gro(os.path.join(self.dir, "frames.gro"), names, size, frames, boxes)
        topology(os.path.join(self.dir, "topol.top"), names, size, len(names) // size)
        with open(os.path.join(self.dir, "run.mdp"), "w") as h:
            h.write(MDP % pbc)
        self.run("grompp", "-f", "run.mdp", "-c", "start.gro", "-p", "topol.top",
                 "-o", "Outputs/topol.tpr", "-maxwarn", "5")
        self.run("trjconv", "-f", "frames.gro", "-s", "Outputs/topol.tpr", "-o",
                 "Outputs/traj.xtc", stdin="0\n")

    def run(self, *args, stdin=""):
        r = subprocess.run([self.gmx] + list(args), cwd=self.dir, env=self.env, text=True,
                           input=stdin, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if r.returncode:
            print(r.stdout[-1500:])
            raise SystemExit("FAIL gmx %s" % args[0])

    def cli(self, *args, **env):
        r = subprocess.run([sys.executable, CLI, self.dir, *args, "--json"], text=True,
                           env=dict(self.env, **env), stdout=subprocess.PIPE)
        return json.loads(r.stdout)

    def gmx_rdf(self, ref, sel, *more):
        self.run("rdf", "-s", "Outputs/topol.tpr", "-f", "Outputs/traj.xtc", "-ref", ref,
                 "-sel", sel, "-bin", "0.002", "-o", "rdf.xvg", "-cn", "cn.xvg", *more)
        r, g = columns(os.path.join(self.dir, "rdf.xvg"))
        # gmx leaves the point at r = 0 out of the second file.
        at, cn = columns(os.path.join(self.dir, "cn.xvg"))
        if abs(at[0] - 0.002) > 1e-6:
            raise SystemExit("FAIL gmx rdf -cn starts at %g nm" % at[0])
        return r, g, [0.0] + cn

    def rdf(self, element, rmax=None):
        more = ["--rmax", str(rmax)] if rmax else []
        ours = self.cli("rdf", "--ref", "element:" + element, "--sel", "element:" + element, *more)
        what = "%s, g(r) of %s%s" % (self.title, element, " to %g nm" % rmax if rmax else "")
        if "series" not in ours or "mdanalysis" not in ours["commands"][-1]:
            check(False, "%s by mdanalysis: %s" % (what, ours.get("error") or ours["notes"]))
            return ours
        name = "name " + element
        r, g, cn = self.gmx_rdf(name, name, *(["-rmax", str(rmax)] if rmax else []))
        x, (mine, count) = ours["x"]["values"], (c["values"] for c in ours["series"])
        n = min(len(r), len(x), len(cn))
        check(n > 100 and (len(x) - len(r) in (0, 1) or not rmax) and
              max(abs(p - q) for p, q in zip(r, x)) < ROUNDING,
              "%s: r is the same (%d points, gmx %d)" % (what, len(x), len(r)))
        dg = [abs(p - q) for p, q in zip(g[:n], mine)]
        dcn = max(abs(p - q) for p, q in zip(cn[:n], count))
        # What one pair more in a bin adds to g there.
        atoms = self.names.count(element)
        density = sum(atoms / (b[0] * b[1] * b[2]) for b in self.boxes) / len(self.boxes)
        one = [1 / (atoms * len(self.frames) * density * v) for v in shells(x[:n], 0.002)]
        pairs = [max(0.0, d - ROUNDING) / o for d, o in zip(dg, one)]
        total = count[n - 1] * atoms * len(self.frames)
        print("     largest difference: g(r) %.4f at %.3f nm (g %.3f), cn(r) %.4f of %.2f; "
              "%.0f of %.0f pairs in another bin" % (max(dg), x[dg.index(max(dg))],
              g[dg.index(max(dg))], dcn, cn[n - 1], sum(pairs) / 2, total))
        check(sum(pairs) <= 1e-4 * total, "%s: the same but for pairs on a bin's edge" % what)
        check(dcn <= ROUNDING + 1e-4 * cn[n - 1], "%s: the same coordination number" % what)
        return ours

    def density(self, element, axis, kind):
        ours = self.cli("density", "--group", "element:" + element, "--axis", axis, "--dens", kind)
        what = "%s, %s density of %s along %s" % (self.title, kind, element, axis)
        if "series" not in ours or "mdanalysis" not in ours["commands"][-1]:
            return check(False, "%s by mdanalysis: %s" % (what, ours.get("error") or ours["notes"]))
        with open(os.path.join(self.dir, "group.ndx"), "w") as h:
            h.write("[ it ]\n" + "\n".join(str(i + 1) for i, n in enumerate(self.names)
                                           if n == element) + "\n")
        self.run("density", "-s", "Outputs/topol.tpr", "-f", "Outputs/traj.xtc", "-n", "group.ndx",
                 "-d", axis.upper(), "-sl", "50", "-dens", kind, "-o", "density.xvg", stdin="it\n")
        z, v = columns(os.path.join(self.dir, "density.xvg"))
        x, mine = ours["x"]["values"], ours["series"][0]["values"]
        mean = sum(v) / len(v)
        dv = max(abs(p - q) for p, q in zip(v, mine)) / mean
        dz = max(abs(p - q) for p, q in zip(z, x))
        print("     largest difference: %.2e of the mean density %.4g, position %.1e nm"
              % (dv, mean, dz))
        # An atom on the face of a slice may fall on the other side.
        atom = 50 / (self.names.count(element) * len(self.frames))
        check(len(v) == len(mine) and dz < 1e-4 and dv <= DENSITY + 2 * atom,
              "%s: the same" % what)


def speed(gmx, env, work, names, frames, edge):
    """Decane's 6400 atoms and half as many again beside them, over 100 frames."""
    size = 9600
    frames = [f + [[p[0] + edge, p[1], p[2]] for p in f][:size - len(f)]
              for f in (frames * 4)[:100]]
    c = Case(gmx, env, work, "speed", names + names[:size - len(names)], 32, frames,
             [(2 * edge, edge, edge)] * 100)
    for label, ref, sel, rmax in (("C with C", "element:C", "element:C", "0"),
                                  ("C with C to 1 nm", "element:C", "element:C", "1.0")):
        used = []
        for hide in (False, True):
            t = time.time()
            r = c.cli("rdf", "--ref", ref, "--sel", sel, "--rmax", rmax,
                      **({"ECCE_MDANALYSIS": "/nonexistent"} if hide else {}))
            used.append(time.time() - t)
        print("speed: %s: mdanalysis %.1f s, gmx %.1f s (%.1f times)%s"
              % (label, used[0], used[1], used[0] / used[1], r.get("error", "")))
    for hide in ("", "/nonexistent"):
        t = time.time()
        c.cli("density", "--group", "all", **({"ECCE_MDANALYSIS": hide} if hide else {}))
        print("speed: density, %s: %.1f s" % ("gmx" if hide else "mdanalysis", time.time() - t))


def main():
    gmx = shutil.which("gmx")
    if not gmx:
        print("SKIP: gmx is not installed")
        return 77
    env = dict(os.environ, ECCE_MDANALYSIS=os.path.abspath(sys.argv[1]), GMX_MAXBACKUP="-1",
               ECCE_GROMACS=gmx)
    env.setdefault("OMP_NUM_THREADS", "2")
    work = tempfile.mkdtemp(prefix="rdf-oracle-")
    try:
        names, frames, edge = stored("gromacs-ar-liquid")
        check(len(names) == 1000 and len(frames) >= 20, "argon: %d frames" % len(frames))
        c = Case(gmx, env, work, "argon", names, 1, frames, [(edge,) * 3] * len(frames))
        c.rdf("Ar")
        c.density("Ar", "z", "number")
        # What is left to gmx, and says so.
        r = c.cli("rdf", "--ref", "all", "--sel", "all", ECCE_MDANALYSIS="/nonexistent/x")
        check("series" in r and any("Done by gmx rdf" in n for n in r["notes"]) and
              any("not found" in n for n in r["notes"]), "without mdanalysis gmx rdf, with a note")
        for args in (("rdf", "--ref", "all", "--sel", "all", "--surf", "mol", "--rmax", "0.5"),
                     ("density", "--group", "all", "--dens", "charge")):
            r = c.cli(*args)
            check("series" in r and " %s " % args[0] in r["commands"][-1] and
                  not any("Done by" in n for n in r["notes"]), "%s %s is still gmx's" % (args[0], args[-3]))
        r = c.cli("rdf", "--ref", "element:Xe", "--sel", "all")
        check("no atoms" in r.get("error", ""), "a wrong selection stays an error")

        names, frames, edge = stored("gromacs-decane-opls")
        check(len(names) == 6400 and len(frames) >= 20, "decane: %d frames" % len(frames))
        first = frames[:6]
        scale = [1 + 0.03 * math.sin(k) for k in range(len(first))]
        npt = [[[s * v for v in p] for p in f] for s, f in zip(scale, first)]
        c = Case(gmx, env, work, "decane in a changing box", names, 32, npt,
                 [(s * edge,) * 3 for s in scale])
        r = c.rdf("C", 1.2)
        near = r["series"][1]["values"][90]
        check(1.79 < near < 1.81, "the bonded carbons are counted: cn(0.18 nm) = %.3f, 18/10" % near)
        c.rdf("H")
        c.density("C", "z", "mass")
        c.density("H", "x", "number")
        c = Case(gmx, env, work, "decane in a tilted box", names, 32, first[:3],
                 [(edge, 0.95 * edge, 0.9 * edge, 0, 0, 0.3 * edge, 0, -0.3 * edge, 0.4 * edge)] * 3)
        c.rdf("C", 1.2)
        c.density("C", "z", "mass")
        if "--speed" in sys.argv:
            speed(gmx, env, work, names, frames, edge)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("%d failed" % failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
