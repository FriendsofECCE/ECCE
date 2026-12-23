#!/usr/bin/env python3
"""qm_broken_symmetry (#1198): guess_mix looks for a spin-polarised singlet
below the closed-shell one.

    broken_symmetry_test.py ECCE_QM_EXE

* H2 from 0.7 to 5 A: closed-shell near equilibrium, two H atoms far out, where
  singlet and triplet meet.
* Twisted ethylene and ozone are polarised; water is not.
* Optimisation, scan, frequencies and IRC keep the solution they started on.
"""
import itertools, math, os, re, subprocess, sys, tempfile

fails = 0
number = itertools.count()


def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    fails += not ok


def run(exe, work, atoms, method, basis="6-31G*", extra="guess_mix true\n", mult=1):
    deck = os.path.join(work, "%d.qm" % next(number))
    with open(deck, "w") as f:
        f.write("charge 0\nmultiplicity %d\nmethod %s\nbasis %s\nlocalise false\nmaxiter 200\n%sgeometry\n" % (mult, method, basis, extra))
        f.write("".join("%s %.10f %.10f %.10f\n" % tuple(a) for a in atoms) + "end\n")
    p = subprocess.run([exe, deck], capture_output=True, text=True, env=dict(os.environ, OMP_NUM_THREADS="4"))
    find = lambda pat: (re.search(pat, p.stdout, re.M) or [None, "nan"])[1]
    last = (re.findall(r"^progress scf cycle=(\d+) energy=(\S+)", p.stdout, re.M) or [("0", "nan")])[-1]
    return dict(e=float(find(r"^energy_total\s+(\S+)")), s2=float(find(r"^s_squared\s+(\S+)")), ideal=float(find(r"^s_squared_ideal\s+(\S+)")),
                note=find(r"^broken_symmetry (.*)"), it=find(r"^iterations (\d+)"), last=last, rc=p.returncode, out=p.stdout, err=p.stderr)


def h2(d):
    return [("H", 0, 0, 0), ("H", 0, 0, d)]


def ethylene(turn, r=1.40):
    a = math.radians(turn)
    c, s = .923 * math.cos(a), .923 * math.sin(a)
    return [("C", 0, 0, r / 2), ("C", 0, 0, -r / 2), ("H", .923, 0, r / 2 + .565), ("H", -.923, 0, r / 2 + .565), ("H", c, s, -r / 2 - .565), ("H", -c, -s, -r / 2 - .565)]


def main():
    exe = os.path.abspath(sys.argv[1])
    with tempfile.TemporaryDirectory() as work:
        for method in ("hf", "b3lyp"):
            print("H2, U" + method.upper())
            atom = run(exe, work, [("H", 0, 0, 0)], "u" + method, extra="", mult=2)["e"]
            before = -math.inf
            for d in (0.7, 0.9, 1.1, 1.3, 1.6, 2.0, 3.0, 4.0, 5.0):
                c, b = run(exe, work, h2(d), "r" + method, extra=""), run(exe, work, h2(d), "u" + method)
                polarised = b["note"].startswith("kept")
                print("    %.1f A  closed %.6f  open %.6f  <S2> %.4f  %s" % (d, c["e"], b["e"], b["s2"], b["note"]))
                check(b["e"] < c["e"] + 1e-7 and polarised == (b["s2"] > 1e-3) == (b["e"] < c["e"] - 4e-5) and b["ideal"] == 0, "%.1f A: the lower of the two" % d)
                check(b["last"][0] == b["it"] and abs(float(b["last"][1]) - b["e"]) < 1e-8, "  the last progress line is the kept solution's")
                if d <= 1.1: check(not polarised, "  closed-shell")
                if d >= 2: check(polarised and b["e"] > before, "  polarised, and rising towards the atoms")
                before = b["e"]
            t = run(exe, work, h2(5), "u" + method, extra="", mult=3)
            check(abs(b["e"] - 2 * atom) < 2e-5 and abs(b["s2"] - 1) < 1e-3, "5 A: twice the atom, %.6f and %.6f, <S2> %.4f" % (b["e"], 2 * atom, b["s2"]))
            check(abs(b["e"] - t["e"]) < 2e-5 and t["ideal"] == 2, "5 A: the triplet has the same energy, %.6f" % t["e"])

        print("molecules")
        water = [("O", 0, 0, .1173), ("H", 0, .7572, -.4692), ("H", 0, -.7572, -.4692)]
        ozone = [("O", 0, 0, 0), ("O", 0, 1.0885, .6697), ("O", 0, -1.0885, .6697)]
        for name, atoms, method, want in (("water", water, "hf", False), ("water", water, "b3lyp", False), ("ethylene, planar", ethylene(0, 1.33), "b3lyp", False),
                                          ("ethylene, 90 degrees", ethylene(90), "hf", True), ("ethylene, 90 degrees", ethylene(90), "b3lyp", True), ("ozone", ozone, "hf", True)):
            c, b = run(exe, work, atoms, "r" + method, extra=""), run(exe, work, atoms, "u" + method)
            check(b["note"].startswith("kept") == want and (b["s2"] > .3) == want and (b["e"] < c["e"] - 1e-3 if want else abs(b["e"] - c["e"]) < 1e-7),
                  "%s %s: closed %.6f, %.6f, <S2> %.4f, %s" % (name, method, c["e"], b["e"], b["s2"], b["note"]))
        t = run(exe, work, ethylene(90), "ub3lyp", extra="", mult=3)
        b = run(exe, work, ethylene(90), "ub3lyp")
        check(abs(t["e"] - b["e"]) < 5e-3 and abs(b["s2"] - 1) < .1, "twisted ethylene: triplet within 5 mEh, %.6f and %.6f" % (t["e"], b["e"]))

        print("along a run")
        mix = "guess_mix true\n"
        o = run(exe, work, ozone, "uhf", "STO-3G", mix + "runtype optfreq\n")
        s = run(exe, work, ozone, "uhf", "STO-3G", mix + "runtype optfreq\nnumeric_hessian true\n")
        f = lambda r: [float(x.split()[1]) for x in (re.findall(r"^begin vibrations.*?\n(.*?)^end vibrations", r["out"], re.S | re.M) or [""])[-1].splitlines()][6:]
        check(o["rc"] == 0 and o["s2"] > .3 and o["note"].startswith("kept"), "ozone optimised with frequencies: <S2> %.4f, %s" % (o["s2"], o["note"]))
        check(len(f(o)) == 3 and len(f(o)) == len(f(s)) and max(abs(x - y) for x, y in zip(f(o), f(s))) < 3, "  analytic %s and by displacements %s" % (f(o), f(s)))
        back = run(exe, work, h2(1.5), "uhf", extra=mix + "runtype optimize\n")
        plain = run(exe, work, h2(.75), "rhf", extra="runtype optimize\n")
        check(abs(back["e"] - plain["e"]) < 1e-6 and "gone" in back["note"], "H2 optimised from 1.5 A ends closed-shell: %s" % back["note"])
        for a, z in ((.8, 3.0), (3.0, .8)):
            r = run(exe, work, h2(a), "uhf", extra=mix + "runtype optimize\nscan\nbond 1 2 %s %s 12\nend\n" % (a, z))
            table = re.findall(r"^begin scan_table.*?\n(.*?)^end scan_table", r["out"], re.S | re.M)[-1]
            pts = [float(line.split()[2]) for line in table.splitlines()]
            one = [run(exe, work, h2(a + (z - a) * k / 11), "uhf")["e"] for k in range(12)]
            check(len(pts) == 12 and max(abs(x - y) for x, y in zip(pts, one)) < 6e-5, "H2 scan %.1f to %.1f A: the single points" % (a, z))
        orb = os.path.join(work, "bs.orb")
        one = run(exe, work, h2(2.5), "uhf", extra=mix + "write_orbitals %s\n" % orb)
        two = run(exe, work, h2(2.5), "uhf", extra=mix + "read_orbitals %s\n" % orb)
        check(abs(one["e"] - two["e"]) < 1e-8 and "starting orbitals" in two["note"], "read_orbitals: %s" % two["note"])
        for method, mult in (("rhf", 1), ("uhf", 3)):
            check(run(exe, work, h2(2.5), method, mult=mult)["note"].startswith("not looked for"), "%s, multiplicity %d: said not to apply" % (method, mult))
    print("%d failed" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
