#!/usr/bin/env python3
"""A stand-in for lmp or ecce-md, for the tests of live frames (#752).

    fake_md.py CONTROL lmp -in DECK -log OUT ...
    fake_md.py CONTROL ecce-md DECK

Writes the trajectory of the deck's length with atoms that leave the box, and
the lines of output its parse needs. CONTROL/stops has the numbers of frames
after which it stops in the middle of a line, until CONTROL/go.<number> is there.
"""
import os
import re
import sys
import time


def wait(path):
    end = time.time() + 300
    while not os.path.exists(path):
        if time.time() > end:
            sys.exit("fake_md: no " + path)
        time.sleep(0.05)


def number(text, pattern, default=0):
    found = re.search(pattern, text, re.M)
    return int(found.group(1)) if found else default


def main():
    control, program = sys.argv[1:3]
    lammps = program == "lmp"
    deck = open(sys.argv[sys.argv.index("-in") + 1] if lammps else sys.argv[3]).read()
    if lammps:
        every, steps = number(deck, r"^dump \S+ \S+ \S+ (\d+)"), number(deck, r"^run (\d+)")
        elements = re.search(r"^dump_modify .* element (.*)", deck, re.M).group(1).split()
        count = number(deck, r"^\s*(\d+) atoms")
        out = open(sys.argv[sys.argv.index("-log") + 1], "w")
        out.write("LAMMPS (2 Apr 2025)\n" + deck.split("# ecce-data begin")[0].replace("quit\n", "") +
                  "   Step Time Temp PotEng KinEng TotEng Press Volume Density Lx Ly Lz Xy Xz Yz\n")
    else:
        every, steps = number(deck, r"^trajectory_every (\d+)"), number(deck, r"^steps (\d+)")
        count = len(re.findall(r"^Ar +[-\d.]+ +[-\d.]+ +[-\d.]+ *$", deck, re.M))
        out = sys.stdout
    stops = open(os.path.join(control, "stops")).read().split() if os.path.exists(os.path.join(control, "stops")) else []
    edge = 20.0
    with open("lammps.lammpstrj" if lammps else "eccemd.gro", "w") as frames:
        for n in range(steps // every + 1):
            #  Atom 1 crosses the box several times, the others stay.
            at = [((a % 7) * 2.5 + (1.7 * n if a == 0 else 0.01 * n), (a // 7) * 2.5, 1.0 + 0.1 * a) for a in range(count)]
            if lammps:
                text = "ITEM: TIMESTEP\n%d\nITEM: NUMBER OF ATOMS\n%d\nITEM: BOX BOUNDS pp pp pp\n" % (n * every, count)
                text += ("0 %g\n" % edge) * 3 + "ITEM: ATOMS id element xu yu zu\n"
                text += "".join("%d %s %.5f %.5f %.5f\n" % ((a + 1, elements[0]) + r) for a, r in enumerate(at))
            else:
                text = "test t= %.5f\n%5d\n" % (0.1 * n, count)
                text += "".join("%5d%-5s%5s%5d%9.4f%9.4f%9.4f\n" % ((a + 1, "Ar", "Ar", a + 1) + tuple(x / 10 for x in r))
                                for a, r in enumerate(at))
                text += "%10.5f%10.5f%10.5f\n" % ((edge / 10,) * 3)
            half = len(text) - 9
            frames.write(text[:half])
            frames.flush()
            if lammps:
                out.write(" ".join("%g" % x for x in [n * every, n * every * 2, 60, -10 - n, 5, -5 - n, 1, edge ** 3, 1,
                                                       edge, edge, edge, 0, 0, 0]) + "\n")
                out.flush()
            if str(n) in stops:
                wait(os.path.join(control, "go.%d" % n))
            frames.write(text[half:])
    out.write("quit\n" if lammps else "ecce-md finished normally\n")


main()
