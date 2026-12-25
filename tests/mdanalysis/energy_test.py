#!/usr/bin/env python3
"""GROMACS energy files read by mdanalysis --edr, and ecce-gmxanalysis energy without gmx (#1146).

Three oracles: what gmx energy gave for the stored files (reference.json; made anew with
--reference), the averages worked out here from every step of a made-up run, written in
each version of the format, and gmx itself on all of these where it is installed.

usage: energy_test.py MDANALYSIS [--reference]
"""
import json
import math
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile

EXE = os.path.abspath(sys.argv[1])
HERE = os.path.dirname(os.path.abspath(__file__))
FILES = os.path.join(HERE, "fixtures", "energy")
CLI = os.path.join(HERE, "..", "..", "scripts", "ecce_gmxanalysis.py")
XTC = os.path.join(HERE, "..", "apps", "fixtures", "umbrella-nacl", "pull", "traj.xtc")
GMX = shutil.which("gmx")
GMX_D = shutil.which("gmx_d")
failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print(("ok    " if ok else "FAIL  ") + what)


def read(path, *args):
    """(exit status, terms, {number: statistics}, rows, notes, message)"""
    r = subprocess.run([EXE, "--edr", path] + list(args), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    lines = [l.split() for l in r.stdout.decode().splitlines()]
    return (r.returncode, [" ".join(w[2:]) for w in lines if w[0] == "term"],
            dict((int(w[1]), w[2:]) for w in lines if w[0] == "average"),
            [[float(v) for v in w[1:]] for w in lines if w[0] == "e"],
            [" ".join(w[1:]) for w in lines if w[0] == "note:"], r.stderr.decode())


def all_terms(path, *args):
    n = len(read(path)[1])
    return read(path, "--terms", ",".join(str(k + 1) for k in range(n)), *args)


def gmx_energy(path, n, *args, gmx=GMX):
    """gmx energy of all n terms: {"names", "stats": [[text...]], "rows"}"""
    with tempfile.TemporaryDirectory() as tmp:
        r = subprocess.run([gmx, "energy", "-f", path, "-o", "e.xvg"] + list(args), cwd=tmp,
                           input="".join("%d\n" % (k + 1) for k in range(n)).encode() + b"0\n",
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        xvg = os.path.join(tmp, "e.xvg")
        if r.returncode or not os.path.exists(xvg):
            return None
        text = open(xvg).read()
        rows = [[float(v) for v in l.split()] for l in text.splitlines() if l and l[0] not in "#@"]
    names = re.findall(r'^@ s\d+ legend "(.*)"', text, re.M)
    table = r.stdout.decode().split("-" * 60)[-1].splitlines()
    stats = []
    for l in table:
        m = re.match(r"^(.{24,}?)\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)\s+\((.*)\)\s*$", l)
        if m:
            stats.append(list(m.groups()[1:]))
    points = re.search(r"All statistics are over (\d+) points( \(frames\))?", r.stdout.decode())
    return {"names": names, "stats": stats, "rows": rows,
            "points": int(points.group(1)) if points else 0, "exact": bool(points and not points.group(2))}


def close(a, b, digits, floor=0.0):
    """a is b, which was printed with this many digits (and a last place of floor)."""
    if math.isnan(a) or math.isnan(b):
        return math.isnan(a) and math.isnan(b)
    return abs(a - b) <= max(1.01 * 10.0 ** (1 - digits) * abs(b), floor)


def compare(what, got, ref):
    rc, _, stats, rows, _, err = got
    if rc or not ref:
        check(False, "%s: %s" % (what, err.strip() or "gmx gave nothing"))
        return
    ok = len(rows) == len(ref["rows"]) and all(
        len(a) == len(b) and all(abs(x - y) <= 1.01e-6 + 1e-6 * abs(y) for x, y in zip(a, b))
        for a, b in zip(rows, ref["rows"]))
    check(ok, "%s: %d frames of %d terms as gmx energy" % (what, len(rows), len(stats)))
    bad = []
    for k, r in enumerate(ref["stats"]):
        s = stats[k + 1]
        size = max(abs(float(r[0])), abs(float(r[2])), 1e-30)
        # The drift is a difference of large sums: compare it on the scale of the term.
        same = (close(float(s[0]), float(r[0]), 6, 1e-6 * size) and
                close(float(s[2]), float(r[2]), 6, 2e-6 * size) and
                close(float(s[3]), float(r[3]), 6, 2e-6 * size) and
                ((s[1] == "-") == (r[1] == "--")) and
                (s[1] == "-" or close(float(s[1]), float(r[1]), 2, 2e-6 * size)) and
                " ".join(s[6:]) == r[4])
        if not same:
            bad.append((k + 1, s, r))
    check(len(ref["stats"]) == len(stats) and not bad,
          "%s: average, error, RMSD, drift, unit as gmx energy %s" % (what, bad[:2] or ""))
    first = stats[1]
    if ref["points"]:
        check((int(first[4]), first[5] == "1") == (ref["points"], ref["exact"]),
              "%s: %s points, from sums: %s" % (what, first[4], first[5]))


# --- a made-up run, written in any version --------------------------------------

def write_edr(path, version, dbl, names, steps, every, dt=0.002, sums=True, extra=True, strings=False):
    """steps[s][k]: term k at step s, all of them; a frame every EVERY steps."""
    R = ">d" if dbl else ">f"
    size = 8 if dbl else 4

    def real(v):
        return struct.pack(R, v)

    def i32(*v):
        return struct.pack(">%di" % len(v), *v)

    def text(s):
        b = s.encode()
        return i32(len(b)) + b + b"\0" * (-len(b) % 4)

    out = [i32(len(names)) if version == 1 else i32(-55555, version, len(names))]
    for n, u in names:
        out.append(text(n))
        if version >= 2:
            out.append(text(u))
    starts = []
    for s in range(0, len(steps), every):
        starts.append(sum(map(len, out)))
        # Version 1 sums over the run so far, the others since the last frame.
        part = steps[0 if version == 1 else max(0, s - every + 1):s + 1]
        nsum = len(part) if sums and len(part) > 1 else 0
        if version == 1:
            out += [real(s * dt), i32(s)]
        else:
            out += [real(-2e10), i32(-7777777, version), struct.pack(">dq", s * dt, s), i32(nsum)]
            if version >= 3:
                out.append(struct.pack(">q", every if s else 1))
            if version >= 5:
                out.append(struct.pack(">d", dt))
        ndisre = 2 if extra and version < 4 else 0
        blocks = 1 if extra else 0
        out.append(i32(len(names), ndisre, blocks))
        if extra:
            if version < 4:
                out.append(i32(3))
            else:       # one of each kind: int, float, double, int64, char, string
                out.append(i32(9, 6 if strings else 5, 0, 1, 1, 3, 2, 1, 3, 2, 4, 5))
                if strings:
                    out.append(i32(5, 2))
        out.append(i32(len(names) * 4 * size, 0, 0))
        for k in range(len(names)):
            v = [row[k] for row in part]
            mean = sum(v) / len(v)
            out.append(real(steps[s][k]))
            if version == 1 or nsum:
                out += [real(sum((x - mean) ** 2 for x in v)), real(sum(v))]
            if version == 1:
                out.append(real(0))
        if extra:
            if version < 4:
                out += [real(1.0)] * (2 * ndisre + 3)
            else:
                out.append(i32(7) + struct.pack(">3f", 1, 2, 3) + struct.pack(">d", 4) +
                           struct.pack(">2q", 5, 6) + i32(1, 2, 3, 4, 5))
                if strings:             # their length stands twice
                    out.append(i32(4) + text("abc") + i32(3) + text("de"))
    with open(path, "wb") as h:
        h.write(b"".join(out))
    return starts


def made_up(n, k=3):
    rng = random.Random(4)
    level = [-5000.0, 300.0, 0.0][:k] + [1.0] * (k - 3)
    return [[level[j] + rng.gauss(0, 10) + 0.02 * s * (j == 1) for j in range(k)] for s in range(n)]


def truth(v):
    """Average, RMSD and point count over every step."""
    m = math.fsum(v) / len(v)
    return m, math.sqrt(math.fsum((x - m) ** 2 for x in v) / len(v)), len(v)


NAMES = [("Potential", "kJ/mol"), ("Temperature", "K"), ("Coul. recip.", "kJ/mol")]


def versions(tmp):
    steps = made_up(501)
    for version in range(1, 6):
        for dbl in (False, True):
            path = os.path.join(tmp, "v%d%s.edr" % (version, "d" if dbl else "s"))
            write_edr(path, version, dbl, NAMES, steps, 10)
            what = "version %d, %s precision" % (version, "double" if dbl else "single")
            rc, _, stats, rows, notes, err = got = all_terms(path)
            if rc:
                check(False, "%s: %s" % (what, err))
                continue
            ok = len(rows) == 51 and not notes and all(
                abs(r[k + 1] - steps[10 * i][k]) < 1e-3 for i, r in enumerate(rows) for k in range(3))
            for k in range(3):
                m, sd, n = truth([row[k] for row in steps])
                s = stats[k + 1]
                # Version 1 in single precision takes differences of sums over the whole run.
                tol = 2e-2 if version == 1 and not dbl else 1e-4
                ok = ok and abs(float(s[0]) - m) < tol and abs(float(s[2]) - sd) < 5 * tol and int(s[4]) == n
            check(ok, "%s: values, and averages over all %d steps" % (what, len(steps)))
            # Before version 4 a block has no type: gmx takes the precision it was built with.
            gmx = GMX_D if dbl and version < 4 else GMX
            if gmx:
                compare(what, got, gmx_energy(path, 3, gmx=gmx))
    path = os.path.join(tmp, "strings.edr")     # gmx 2025 itself crashes on these; no program writes them
    write_edr(path, 5, False, NAMES, steps, 10, strings=True)
    check(len(all_terms(path)[3]) == 51 and not all_terms(path)[4], "blocks of strings are passed over")
    path = os.path.join(tmp, "frames.edr")
    write_edr(path, 5, False, NAMES, steps, 10, sums=False)
    got = all_terms(path)
    m, sd, n = truth([row[0] for row in steps[::10]])
    s = got[2][1]
    check(abs(float(s[0]) - m) < 1e-3 and abs(float(s[2]) - sd) < 1e-3 and s[4:6] == [str(n), "0"],
          "without sums: averages over the %d frames" % n)
    if GMX:
        compare("without sums", got, gmx_energy(path, 3))
        path = os.path.join(tmp, "v5s.edr")
        compare("part of the run", all_terms(path, "--from", "0.21", "--to", "0.7"),
                gmx_energy(path, 3, "-b", "0.21", "-e", "0.7"))


def damaged(tmp):
    steps = made_up(41)
    whole, bad = os.path.join(tmp, "whole.edr"), os.path.join(tmp, "bad.edr")
    for version, dbl, extra in ((5, False, False), (5, True, True), (3, False, False), (1, False, True)):
        starts = write_edr(whole, version, dbl, NAMES, steps, 10, extra=extra)
        data = open(whole, "rb").read()
        ref = all_terms(whole)[3]
        wrong = []
        # Any length a killed run can leave: all near the frame edges, some between.
        cuts = [c for c in range(len(data)) if c % 9 == 0 or any(abs(c - s) < 5 for s in starts)]
        for cut in cuts:
            with open(bad, "wb") as h:
                h.write(data[:cut])
            rc, _, _, rows, notes, err = read(bad, "--terms", "1,2,3")
            n = sum(s <= cut for s in starts[1:])       # whole frames
            at_edge = cut in starts
            fine = (rc == 1 and err.strip() and not rows) if n == 0 else (
                rc == 0 and rows == ref[:n] and len(notes) == (0 if at_edge else 1))
            if not fine:
                wrong.append((cut, rc, len(rows), n, notes, err))
        check(not wrong, "version %d: cut at each of %d places: the whole frames, and a note %s"
              % (version, len(cuts), wrong[:1] or ""))
    starts = write_edr(whole, 5, False, NAMES, steps, 10)
    data = open(whole, "rb").read()
    with open(bad, "wb") as h:
        h.write(data[:starts[3]] + b"\x11" * 40 + data[starts[3] + 40:])
    rc, _, _, rows, notes, _ = read(bad, "--terms", "1")
    check(rc == 0 and len(rows) == 3 and "damaged after 0.04 ps" in " ".join(notes), "damaged in the middle: %s" % notes)
    rng = random.Random(1)
    codes = set()
    for _ in range(150):                        # any bytes: an answer or a message, never a crash
        b = bytearray(data)
        for _ in range(3):
            b[rng.randrange(len(b))] = rng.randrange(256)
        with open(bad, "wb") as h:
            h.write(b)
        codes.add(read(bad, "--terms", "1")[0])
    check(codes <= {0, 1}, "random damage: exit status %s" % sorted(codes))
    for content, word in ((b"", "empty"), (b"no energy file at all", "not a GROMACS energy file"),
                          (struct.pack(">3i", -55555, 6, 1) + b"\0" * 40, "version 6")):
        with open(bad, "wb") as h:
            h.write(content)
        rc, _, _, _, _, err = read(bad)
        check(rc == 1 and word in err, "%s: %s" % (word, err.strip()[-90:]))


def without_gmx(tmp):
    """ecce-gmxanalysis on a stored run, on a computer that has no GROMACS."""
    env = dict(os.environ, ECCE_MDANALYSIS=EXE, ECCE_GROMACS=os.path.join(tmp, "no-gmx"))
    run = os.path.join(tmp, "run", "Outputs")
    os.makedirs(run)

    def cli(*args):
        r = subprocess.run([sys.executable, CLI, os.path.dirname(run)] + list(args) + ["--json"],
                           env=env, stdout=subprocess.PIPE)
        return json.loads(r.stdout)
    shutil.copy(os.path.join(FILES, "single.edr"), os.path.join(run, "ener.edr"))
    ref = json.load(open(os.path.join(FILES, "reference.json")))["single"]
    names = [n.replace(" ", "-") for n in ref["names"]]
    got = cli("energy")
    check(got.get("terms") == names, "energy lists the %d terms" % len(names))
    # Asked for in another order than the file's: each keeps its own numbers.
    order = [names.index("Density"), names.index("LJ-(SR)")]
    got = cli("energy", "--terms", "density,LJ (SR)")
    ok = "error" not in got and [s["name"] for s in got["series"]] == ["Density", "LJ-(SR)"]
    check(ok and all(abs(v - r[k + 1]) < 2e-3 for s, k in zip(got["series"], order)
                     for v, r in zip(s["values"], ref["rows"])) and
          all(abs(s["average"] - float(ref["stats"][k][0])) < 2e-2 for s, k in zip(got["summary"], order)),
          "the terms in the order asked for %s" % got.get("error", ""))
    check(ok and [s["unit"] for s in got["series"]] == ["kg m⁻³", "kJ/mol"] and "gmx" not in got,
          "units, and no gmx was started")
    check("no term 'Nonsense'" in cli("energy", "--terms", "Nonsense").get("error", ""), "an unknown term is named")
    got = cli("groups")
    check("energy" not in got.get("needs_gmx", {"energy": 1}), "the panel is not told that energy needs gmx")
    # Energies without a trajectory are a run that can be analysed.
    check("Only the energies" in got.get("error", ""), "no trajectory: what can be analysed %s" % got.get("error", ""))
    data = open(os.path.join(FILES, "single.edr"), "rb").read()
    with open(os.path.join(run, "ener.edr"), "wb") as h:
        h.write(data[:-100])
    got = cli("energy", "--terms", "Potential")
    check(len(got["x"]["values"]) == len(ref["rows"]) - 1 and any("ends inside" in n for n in got["notes"]),
          "a cut file: the rest, and a note %s" % got.get("notes"))
    # At constant volume the file has no Volume; the box is then that of the trajectory.
    pressures = [(p, "bar") for p in ("Pres-XX", "Pres-XY", "Pres-XZ", "Pres-YY", "Pres-YZ", "Pres-ZZ")]
    steps = made_up(2001, 7)
    write_edr(os.path.join(run, "ener.edr"), 5, False, pressures + [("Temperature", "K")],
              [r[2:] + [0.0, 300.0] for r in steps], 1)
    shutil.copy(XTC, os.path.join(run, "traj.xtc"))
    got = cli("viscosity")
    check("error" not in got and got.get("summary"), "viscosity at constant volume %s" % got.get("error", ""))


if "--reference" in sys.argv:
    refs = {}
    for name in ("single", "double", "blocks"):
        path = os.path.join(FILES, name + ".edr")
        refs[name] = gmx_energy(path, len(read(path)[1]))
    with open(os.path.join(FILES, "reference.json"), "w") as h:
        h.write("{\n" + ",\n".join('"%s": %s' % (k, json.dumps(v)) for k, v in refs.items()) + "\n}\n")
    sys.exit(0)

with open(os.path.join(FILES, "reference.json")) as h:
    for name, ref in json.load(h).items():
        path = os.path.join(FILES, name + ".edr")
        check(read(path)[1] == ref["names"], "%s.edr: the names of the terms" % name)
        compare(name + ".edr", all_terms(path), ref)
        if GMX:
            compare(name + ".edr, gmx here", all_terms(path), gmx_energy(path, len(ref["names"])))
with tempfile.TemporaryDirectory() as tmp:
    versions(tmp)
    damaged(tmp)
    without_gmx(tmp)
print("gmx compared too" if GMX else "no gmx here: compared with its stored numbers only")
print("FAILED: %d" % failed if failed else "all ok")
sys.exit(1 if failed else 0)
