#!/usr/bin/env python3
"""ECCE-QM refines an ensemble in one run (#1590).

    refine_test.py ECCE-QM-EXE [WORKDIR]

Three torsion geometries of H2O2 at HF/STO-3G: runtype refine_energy and
refine_opt give a conformer_table sorted by the new energy, one failed member
is reported and skipped, and a run in which every member fails ends non-zero.
"""
import math, os, re, subprocess, sys, tempfile

TORSIONS = (90.0, 120.0, 180.0)   # degrees, members 1 to 3
OO, OH, ANGLE = 1.45, 0.97, math.radians(100.0)


def h2o2(torsion):
    """H-O-O-H with the given H-O-O-H torsion, as (symbol, x, y, z) in angstrom."""
    t = math.radians(torsion)
    hx, hz = OH * math.cos(math.pi - ANGLE), OH * math.sin(math.pi - ANGLE)
    return [("O", 0.0, 0.0, 0.0), ("O", OO, 0.0, 0.0),
            ("H", -hx, hz, 0.0),
            ("H", OO + hx, hz * math.cos(t), hz * math.sin(t))]


def deck(runtype, members, extra=""):
    text = "charge 0\nmultiplicity 1\nmethod hf\nbasis STO-3G\nruntype %s\n%s\nensemble\n" % (runtype, extra)
    for k, source, atoms in members:
        text += "member %d source_energy_kcal %.3f\n" % (k, source)
        text += "".join("%s %.8f %.8f %.8f\n" % a for a in atoms)
    return text + "end\n"


def run(exe, work, name, text):
    path = os.path.join(work, name)
    with open(path + ".qm", "w") as f:
        f.write(text)
    p = subprocess.run([exe, "-o", path + ".qmout", path + ".qm"], capture_output=True, text=True)
    out = open(path + ".qmout").read() if os.path.exists(path + ".qmout") else ""
    return p.returncode, out, p.stderr


def table(out):
    m = re.search(r"^begin conformer_table .*\n((?:.*\n)*?)end conformer_table", out, re.M)
    rows = [l.split() for l in m.group(1).splitlines() if l.strip() and not l.startswith("#")] if m else []
    return [dict(rank=int(r[0]), e=float(r[1]), kj=float(r[2]), kcal=float(r[3]), mirror=int(r[4]),
                 pop=float(r[5]), source=int(r[6])) for r in rows]


def blocks(out):
    got = []
    for m in re.finditer(r"^begin conformer (\d+) relative_kcal (\S+)  # index symbol x y z \(angstrom\)\n((?:.*\n)*?)end conformer", out, re.M):
        atoms = [l.split() for l in m.group(3).splitlines()]
        got.append((int(m.group(1)), [(a[1], *map(float, a[2:5])) for a in atoms]))
    return got


def main():
    exe = sys.argv[1]
    work = sys.argv[2] if len(sys.argv) > 2 else tempfile.mkdtemp(prefix="refine_")
    os.makedirs(work, exist_ok=True)
    fails = []

    def check(ok, what):
        if not ok:
            fails.append(what)
            print("FAIL", what)

    good = [(k + 1, 0.0, h2o2(t)) for k, t in enumerate(TORSIONS)]
    broken = [("O", 0.0, 0.0, 0.0), ("O", 0.0, 0.0, 0.0), ("H", 1.0, 0.0, 0.0), ("H", 0.0, 1.0, 0.0)]

    for runtype in ("refine_energy", "refine_opt"):
        rc, out, err = run(exe, work, runtype, deck(runtype, good + [(4, 0.0, broken)]))
        check(rc == 0, "%s: exit code %d with one bad member of four: %s" % (runtype, rc, err.strip()[-200:]))
        t = table(out)
        check(len(t) == 3, "%s: %d rows in the conformer_table, want 3" % (runtype, len(t)))
        check([r["e"] for r in t] == sorted(r["e"] for r in t), "%s: rows not sorted by energy" % runtype)
        check([r["rank"] for r in t] == list(range(1, len(t) + 1)), "%s: ranks are not 1..n" % runtype)
        check(sorted(r["source"] for r in t) == [1, 2, 3], "%s: source_rank is not a permutation of 1..3" % runtype)
        check(all(r["mirror"] == 1 for r in t), "%s: mirror_images is not 1" % runtype)
        check(re.search(r"^refine_failed 4 \S", out, re.M) is not None, "%s: no refine_failed 4 line" % runtype)
        check("progress refine member=4/4" in out, "%s: no progress line for the last member" % runtype)
        check(len(re.findall(r"^energy_total ", out, re.M)) == 1, "%s: the run's own energy_total is not written once" % runtype)
        # GEOMTRACE takes both block kinds: one frame per conformer only if no opt steps are echoed.
        check(not re.search(r"^(begin geometry|energy_step) ", out, re.M),
              "%s: optimisation steps echoed, so the trace has more frames than the conformer table" % runtype)
        if not t:
            continue
        check(abs(t[0]["kj"]) < 1e-9 and abs(sum(r["pop"] for r in t) - 1) < 2e-3,
              "%s: first row not at 0 kJ/mol or populations do not add to 1" % runtype)
        b = blocks(out)
        check(len(b) == len(t) and [i for i, _ in b] == list(range(1, len(t) + 1)), "%s: conformer blocks do not match the table" % runtype)
        if b:
            src = dict((k, a) for k, _, a in good)[t[0]["source"]]
            moved = max(abs(x - y) for (_, *p), (_, *q) in zip(b[0][1], src) for x, y in zip(p, q))
            if runtype == "refine_opt":
                check(moved > 1e-3, "refine_opt: the lowest geometry is the input geometry (moved %.2g)" % moved)
            else:
                check(moved < 1e-6, "refine_energy: the lowest geometry differs from the input (%.2g)" % moved)
        energies = {runtype: [r["e"] for r in t]}
        if runtype == "refine_energy":
            # The lowest member's energy is what a plain energy run of it gives.
            low = dict((k, a) for k, _, a in good)[t[0]["source"]]
            rc1, out1, _ = run(exe, work, "single", deck("energy", [(1, 0.0, low)]).replace("ensemble\nmember 1 source_energy_kcal 0.000\n", "geometry\n"))
            m = re.search(r"^energy_total\s+(\S+)", out1, re.M)
            m2 = re.search(r"^energy_total\s+(\S+)", out, re.M)
            check(m and m2 and abs(float(m.group(1)) - float(m2.group(1))) < 1e-8, "refine_energy: energy_total is not the lowest member's")
            check(m2 and abs(float(m2.group(1)) - t[0]["e"]) < 1e-8, "refine_energy: table row 1 is not the energy_total")
            single = [r["e"] for r in t]
        else:
            check(min(r["e"] for r in t) <= min(single) + 1e-9, "refine_opt: no lower than the single points")

    # A window in kJ/mol on the source energies: members 1 and 2 are within 2 kJ/mol of the lowest.
    members = [(1, 0.0, h2o2(90.0)), (2, 0.4, h2o2(120.0)), (3, 9.0, h2o2(180.0))]
    rc, out, err = run(exe, work, "window", deck("refine_energy", members, "refine_window 5"))
    check(rc == 0 and len(table(out)) == 2 and sorted(r["source"] for r in table(out)) == [1, 2],
          "refine_window 5: want members 1 and 2 only, got %s" % [r["source"] for r in table(out)])

    # Every member bad: the run fails.
    rc, out, err = run(exe, work, "allbad", deck("refine_energy", [(1, 0.0, broken), (2, 0.0, broken)]))
    check(rc != 0, "all members failed but the exit code is 0")
    check(len(re.findall(r"^refine_failed ", out, re.M)) == 2, "all bad: want two refine_failed lines")

    print("refine_test:", "FAILED" if fails else "ok")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
