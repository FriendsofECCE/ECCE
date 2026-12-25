#!/usr/bin/env python3
"""ecce-xrd against its stored output (reference.tar.xz), option by option.

    xrd_reference.py                 compare; exit 1 on a difference
    xrd_reference.py --store FILE    write a new reference
    xrd_reference.py --times         run times of the large cases

Numbers must agree to one unit in the last printed digit, JSON and .npy numbers
to 1e-9 relative, picture pixels to one grey level.  Standard library only.
"""
import argparse
import io
import json
import math
import os
import re
import struct
import subprocess
import sys
import tarfile
import tempfile
import time
import zipfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SCRIPT = os.path.join(ROOT, "scripts", "ecce_xrd.py")
REFERENCE = os.path.join(HERE, "reference.tar.xz")
CIF = os.path.join(ROOT, "tests", "fixtures", "cif")
LIB = os.path.join(ROOT, "data", "client", "StructureLibrary")


def find(name, below=""):
    for d, _, files in os.walk(os.path.join(LIB, below)):
        if name in files:
            return os.path.join(d, name)
    raise SystemExit("no %s in %s" % (name, LIB))


def inputs(d):
    """The structures and measured patterns the cases name, by {name}."""
    def put(name, text):
        p = os.path.join(d, name)
        with open(p, "w", newline="\n") as f:
            f.write(text)
        return p
    out = {os.path.splitext(n)[0]: os.path.join(CIF, n) for n in os.listdir(CIF) if n.endswith(".cif")}
    out["helix"] = find("Alpha-helix_polyAla.mvm")
    out["dna"] = find("B-DNA_20bp.mvm")
    out["ethene"] = find("Ethene.mvm", "Small_organic_molecules")   # also a ligand of that name
    # a low-symmetry cell of many atoms: no two numbers fall on a round value
    els = ["Si", "O", "Al", "O", "C", "N", "O", "H"]

    def cell(n, a):
        rows = []
        for i in range(n):
            x = [(0.137 + i * g) % 1.0 for g in (0.7548776662, 0.5698402910, 0.4301597090)]
            rows.append("%s %.5f %.5f %.5f" % (els[i % 8], a * (x[0] + 0.1 * x[1]), a * 0.95 * x[1] + 0.3 * x[2],
                                               a * 1.1 * x[2]))
        lat = "%.4f 0 0 %.4f %.4f 0 0 0.3 %.4f" % (a, 0.1 * a, 0.95 * a, 1.1 * a)
        return "%d\nLattice=\"%s\"\n%s\n" % (n, lat, "\n".join(rows))
    out["tric"] = put("tric.xyz", cell(24, 7.3))
    out["big"] = put("big.xyz", cell(400, 19.0))
    out["pdb"] = put("ions.pdb", (
        "CRYST1    5.640    5.640    5.640  90.00  90.00  90.00 P 1           1\n" + "".join(
            "HETATM%5d %-4s UNK A   1    %8.3f%8.3f%8.3f  1.00  0.00          %2s%s\n"
            % (i + 1, el, x * 5.64, y * 5.64, z * 5.64, el, q)
            for i, (el, q, x, y, z) in enumerate(
                [("NA", "1+", 0, 0, 0), ("NA", "1+", .5, .5, 0), ("NA", "1+", .5, 0, .5), ("NA", "1+", 0, .5, .5),
                 ("CL", "1-", .5, 0, 0), ("CL", "1-", 0, .5, 0), ("CL", "1-", 0, 0, .5), ("CL", "1-", .5, .5, .5)]))
        + "END\n"))
    tt = [10 + 0.05 * k for k in range(1400)]
    count = ["%.1f" % (40 + 9000 * math.exp(-(t - 31.7) ** 2 / 0.02) + 5000 * math.exp(-(t - 45.4) ** 2 / 0.03))
             for t in tt]
    out["columns"] = put("columns.txt", "# 2theta counts\n" + "".join("%.2f; %s\n" % p for p in zip(tt, count)))
    out["xrdml"] = put("scan.xrdml", (
        '<xrdMeasurements xmlns="http://www.xrdml.com/XRDMeasurement/1.5"><xrdMeasurement><scan><dataPoints>'
        '<positions axis="2Theta" unit="deg"><startPosition>10.0</startPosition><endPosition>79.95</endPosition>'
        '</positions><intensities unit="counts">%s</intensities></dataPoints></scan></xrdMeasurement>'
        '</xrdMeasurements>' % " ".join(count)))
    out["brml"] = os.path.join(d, "scan.brml")
    with zipfile.ZipFile(out["brml"], "w") as z:
        z.writestr("Experiment0/RawData0.xml", "<RawData><DataRoutes><DataRoute>%s</DataRoute></DataRoutes></RawData>"
                   % "".join("<Datum>1,1,%.2f,%.3f,%s</Datum>" % (t, t / 2, c) for t, c in zip(tt, count)))
    return out


# (name, arguments, files written).  {x} is a structure, @x a file of the case.
CASES = [
    ("powder-" + s, "powder {%s} --table @t.csv --out @p.csv --step 0.05" % s, "t.csv p.csv")
    for s in ("nacl", "kcl", "cscl", "cu", "si", "graphite", "quartz", "quartz_esd", "srtio3", "co2", "licoo2",
              "nacl_nosymops", "nacl_partial", "tric", "pdb")
] + [
    ("powder-default", "powder {quartz} --out @p.csv", "p.csv"),
    ("powder-png", "powder {quartz} --out @p.png --measured {columns}", "p.png"),
    ("powder-json", "powder {licoo2} --json --tt-max 60", ""),
    ("powder-cu-tube", "powder {quartz} --source cu --out @p.csv --step 0.05", "p.csv"),
    ("powder-mo", "powder {tric} --source mo --tt-min 3 --tt-max 25 --out @p.csv --step 0.05", "p.csv"),
    ("powder-co-single", "powder {si} --source co --no-doublet --json", ""),
    ("powder-gauss", "powder {quartz} --eta 0 --fwhm 0.25 --keep-area --step 0.05 --out @p.csv", "p.csv"),
    ("powder-lorentz", "powder {quartz} --eta 1 --fwhm 0.07 --step 0.05 --out @p.csv --B 1.2", "p.csv"),
    ("powder-plates", "powder {graphite} --pref 0,0,1 --pref-r 0.6 --step 0.05 --out @p.csv --table @t.csv", "p.csv t.csv"),
    ("powder-needles", "powder {licoo2} --pref 1,1,0 --pref-r 1.8 --json", ""),
    ("powder-fixed", "powder {tric} --slit fixed --slit-angle 1 --step 0.05 --out @p.csv", "p.csv"),
    ("powder-auto", "powder {tric} --slit auto --step 0.05 --out @p.csv", "p.csv"),
    ("powder-ions", "powder {kcl} --ions K=1,Cl=-1 --json", ""),
    ("powder-pdb-ions", "powder {pdb} --ions auto --json --dtol 0.01 --min-intensity 1", ""),
    ("powder-columns", "powder {nacl} --measured {columns} --step 0.05 --out @p.csv", "p.csv"),
    ("powder-xrdml", "powder {nacl} --measured {xrdml} --step 0.05 --out @p.csv", "p.csv"),
    ("powder-brml", "powder {nacl} --measured {brml} --step 0.05 --out @p.csv", "p.csv"),
    ("powder-none", "powder {cu} --tt-min 5 --tt-max 20", ""),
    ("powder-molecule", "powder {ethene}", ""),
] + [
    ("reflection-%s-%s" % (s, h.replace(" ", "_")), "reflection {%s} %s" % (s, h), "")
    for s, h in (("nacl", "2 0 0"), ("nacl", "1 0 0"), ("si", "2 0 0"), ("si", "2 2 2"), ("cu", "1 1 0"), ("cscl", "1 0 0"),
                 ("quartz", "0 0 1"), ("quartz", "1 0 1"), ("graphite", "0 0 1"), ("srtio3", "3 1 1"), ("co2", "1 0 0"),
                 ("licoo2", "1 0 4"), ("licoo2", "1 0 0"), ("nacl_partial", "1 1 1"), ("tric", "1 2 -1"), ("big", "2 1 0"),
                 ("nacl", "9 9 9"), ("nacl", "0 0 0"))
] + [
    ("reflection-json", "reflection {quartz} 1 1 2 --json --B 0.8 --source mo", ""),
    ("reflection-ions", "reflection {nacl} 1 1 1 --ions Na=1,Cl=-1 --out @r.txt", "r.txt"),
    ("factors", "factors", ""),
    ("factors-csv", "factors --species Na+,Cl-,O2-,Fe,Cu9+ --step 1 --out @f.csv", "f.csv"),
    ("factors-json", "factors {srtio3} --source mo --tt-min 1 --tt-max 170 --json", ""),
    ("factors-ions", "factors {pdb} --ions auto --step 10", ""),
    ("layer", "layer {nacl} --out @l.csv --out @l.png --geometry @g.txt", "l.csv l.png g.txt"),
    ("layer-h1", "layer {quartz} --zone h=1 --resolution 0.8 --out @l.png --show-absent --scale sqrt", "l.png"),
    ("layer-k0", "layer {licoo2} --zone k=0 --scale-to layer --out @l.png --scale linear --show-absent", "l.png"),
    ("layer-110", "layer {si} --normal 1 1 0 --offset 2 --json --B 0.5", ""),
    ("layer-111", "layer {tric} --normal 1 1 1 --wavelength 1.5406 --size 400 --out @l.png --geometry @g.txt", "l.png g.txt"),
    ("layer-far", "layer {cu} --zone l=9", ""),
    ("layer-ions", "layer {kcl} --ions K=1,Cl=-1", ""),
    ("debye", "debye {ethene} --step 0.1 --out @d.csv", "d.csv"),
    ("debye-histogram", "debye {dna} --step 0.5 --out @d.csv --out @d.png", "d.csv d.png"),
    ("debye-cif", "debye {nacl_partial} --step 0.5 --json --B 1", ""),
    ("debye-doublet", "debye {helix} --source cu --step 0.5 --tt-max 60 --out @d.csv --measured {columns}", "d.csv"),
    ("debye-part", "debye {helix} --select 1-40,57 --step 0.5 --tt-min 0 --json", ""),
    ("fibre", "fibre {helix} --pixels 60 --out @f.csv --out @f.png --geometry @g.txt", "f.csv f.png g.txt"),
    ("fibre-dna", "fibre {dna} --pixels 80 --transform helical --out @f.png --out @f.npy", "f.png f.npy"),
    ("fibre-finite", "fibre {helix} --pixels 60 --transform finite --step 0.01 --out @f.csv", "f.csv"),
    ("fibre-sharp", "fibre {helix} --pixels 60 --misalignment 0 --length-broadening 0 --out @f.npy --out @f.png --scale sqrt",
     "f.npy f.png"),
    ("fibre-tilt", "fibre {helix} --pixels 50 --tilt 12 --misalignment 4 --transform finite --step 0.01 --out @f.csv", "f.csv"),
    ("fibre-rz", "fibre {dna} --pixels 60 --map rz --rmax 0.4 --zmax 0.35 --out @f.csv --out @f.png --no-invert --gamma 0.7",
     "f.csv f.png"),
    ("fibre-axis", "fibre {helix} --pixels 41 --axis 0.1,0.2,1 --transform finite --step 0.01 --scale linear --out @f.png "
     "--out @f.npy --B 5", "f.png f.npy"),
    ("fibre-selection", "fibre {helix} --select 1-60 --axis selection --pixels 40 --transform finite --step 0.01 --json", ""),
    ("fibre-json", "fibre {dna} --pixels 40 --json", ""),
    ("fibre-none", "fibre {ethene} --transform helical", ""),
    ("frame", "frame {nacl} --no-noise --pixels 200 --out @f.csv --out @f.png --out @f.npy --geometry @g.txt",
     "f.csv f.png f.npy g.txt"),
    ("frame-dark", "frame {quartz} --no-noise --pixels 300 --osc 40 --dark --label 6 --rings --out @f.png", "f.png"),
    ("frame-light", "frame {srtio3} --no-noise --pixels 300 --osc 360 --label 9 --rings 2.0,1.2 --no-beamstop --mosaic 1 "
     "--gamma 1 --out @f.png --out @f.csv", "f.png f.csv"),
    ("frame-axis", "frame {licoo2} --axis 1,2,0.5 --orient 80,20,5 --source cu --distance 40 --phi 30 --osc 25 --pixels 100 "
     "--out @f.csv", "f.csv"),
    ("frame-ions", "frame {pdb} --ions auto --axis z --wavelength 0.9 --B 0 --osc 90 --pixels 100 --out @f.csv", "f.csv"),
]

# no stored output: only how long they take
LARGE = [
    ("powder, 400 atoms", "powder {big} --out @p.csv"),
    ("powder, 24 atoms", "powder {tric} --out @p.png"),
    ("layer, 400 atoms", "layer {big} --resolution 0.8 --out @l.png"),
    ("reflection, 400 atoms", "reflection {big} 7 5 3"),
    ("debye, DNA, doublet", "debye {dna} --source cu --out @d.csv"),
    ("debye, 400 atoms, 0.05", "debye {big} --step 0.05 --out @d.csv"),
    ("fibre, DNA, helical", "fibre {dna} --out @f.png"),
    ("fibre, DNA, finite", "fibre {dna} --transform finite --out @f.png"),
    ("fibre, 600 pixels, csv", "fibre {helix} --pixels 600 --out @f.csv"),
    ("frame, 1000 pixels", "frame {quartz} --osc 360 --out @f.png"),
    ("frame, 400 atoms", "frame {big} --osc 20 --out @f.png"),
    ("factors", "factors --step 0.05 --out @f.csv"),
]


def hide_numpy(d):
    """From here on Python cannot import numpy, in the runs either."""
    os.mkdir(os.path.join(d, "hide"))
    with open(os.path.join(d, "hide", "numpy.py"), "w") as f:
        f.write("raise ImportError('numpy is not to be used')\n")
    os.environ["PYTHONPATH"] = os.path.join(d, "hide")
    return subprocess.run([sys.executable, "-c", "import numpy"], stderr=subprocess.DEVNULL).returncode != 0


def run(args, files, d, given):
    """[(name, bytes)] of a run: its text, exit code and files."""
    cmd = [a if "{" not in a else given[a[1:-1]] for a in args.split()]
    cmd = [os.path.join(d, a[1:]) if a.startswith("@") else a for a in cmd]
    p = subprocess.run([sys.executable, SCRIPT] + cmd, capture_output=True, cwd=d)
    # run times and folders are not results
    text = re.sub(rb'"seconds": [0-9.]+', b'"seconds": 0', p.stdout.replace(b"\r\n", b"\n"))
    text = re.sub(rb" in [0-9.]+ s\n", b" in 0 s\n", text)
    err = p.stderr.replace(b"\r\n", b"\n")
    for folder in (d, CIF, LIB):
        err = err.replace(folder.encode() + os.sep.encode(), b"")
    out = [("stdout.txt", text), ("stderr.txt", err), ("exit.txt", b"%d\n" % p.returncode)]
    for name in files.split():
        path = os.path.join(d, name)
        if os.path.exists(path):
            with open(path, "rb") as f:
                out.append((name, f.read()))
            os.remove(path)
        else:
            out.append((name, b""))
    return out


def pixels(png):
    """(header, bytes without the filter column) of a PNG written with filter 0."""
    pos, head, data = 8, None, b""
    while pos < len(png):
        n, tag = struct.unpack(">I4s", png[pos:pos + 8])
        if tag == b"IHDR":
            head = struct.unpack(">IIBB", png[pos + 8:pos + 18])
        elif tag == b"IDAT":
            data += png[pos + 8:pos + 8 + n]
        pos += 12 + n
    raw = zlib.decompress(data)
    row = head[0] * (3 if head[3] == 2 else 1) + 1
    return head, b"".join(raw[k + 1:k + row] for k in range(0, len(raw), row))


def npy(data):
    n = struct.unpack("<H", data[8:10])[0]
    head = eval(data[10:10 + n].decode("latin-1"), {"__builtins__": {}})
    if head["descr"] != "<f8" or head["fortran_order"]:
        raise ValueError("not a plain table of doubles")
    k = head["shape"][0] * head["shape"][1]
    return head["shape"], struct.unpack("<%dd" % k, data[10 + n:10 + n + 8 * k])


NUMBER = re.compile(r"[-+]?(?:\d+\.\d*|\.\d+|\d+)(?:[eE][-+]?\d+)?|nan|inf")


def unit(t):
    """One unit in the last digit of a number as printed."""
    m, _, e = t.lower().partition("e")
    return 10.0 ** (int(e or 0) - (len(m.partition(".")[2])))


def differ(name, old, new, as_json):
    """(what is wrong or "", numbers or pixels that moved within the limit)."""
    if old == new:
        return "", 0
    if not old or not new:
        return "one of the two is empty", 0
    if name.endswith(".png"):
        (h1, a), (h2, b) = pixels(old), pixels(new)
        if h1 != h2:
            return "size %s, was %s" % (h2, h1), 0
        off = [abs(x - y) for x, y in zip(a, b) if x != y]
        bad = sum(1 for v in off if v > 1)
        return ("%d values of the picture differ by more than 1" % bad if bad else ""), len(off)
    if name.endswith(".npy"):
        (s1, a), (s2, b) = npy(old), npy(new)
        if s1 != s2:
            return "shape %s, was %s" % (s2, s1), 0
        top = max(abs(v) for v in a)
        bad = [(x, y) for x, y in zip(a, b) if abs(x - y) > 1e-9 * abs(x) + 1e-13 * top]
        return ("%d numbers differ, first %r, was %r" % (len(bad), bad[0][1], bad[0][0]) if bad else ""), \
            sum(x != y for x, y in zip(a, b))
    a, b = old.decode("utf-8"), new.decode("utf-8").replace("\r\r\n", "\r\n")
    # an absent reflection is a sum that cancels: 1e-28 is rounding, not a result
    a, b = (re.sub(r"  +", " ", re.sub(r"\b\d(?:\.\d+)?e-(?:1[2-9]|[2-9]\d)\b", "0", t)) for t in (a, b))
    if NUMBER.sub("#", a) != NUMBER.sub("#", b):
        for x, y in zip(a.splitlines(), b.splitlines()):
            if NUMBER.sub("#", x) != NUMBER.sub("#", y):
                return "text %r, was %r" % (y[:120], x[:120]), 0
        return "%d lines, were %d" % (len(b.splitlines()), len(a.splitlines())), 0
    moved = 0
    for x, y in zip(NUMBER.findall(a), NUMBER.findall(b)):
        if x == y:
            continue
        u, v = float(x), float(y)
        # JSON prints all digits: rounding noise of a sum that cancels is absolute
        limit = 1e-9 * max(abs(u), 1e-3) if as_json else max(1.01 * max(unit(x), unit(y)), 1e-12 * abs(u))
        if not abs(u - v) <= limit:
            return "%s, was %s" % (y, x), moved
        moved += 1
    return "", moved


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--store")
    p.add_argument("--times", action="store_true")
    p.add_argument("--only", default="", help="cases whose name starts with this")
    a = p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        given = inputs(d)
        if a.times:
            for name, args in LARGE:
                best = 1e9
                for _ in range(2):
                    t = time.time()
                    out = run(args, "", d, given)
                    best = min(best, time.time() - t)
                print("%-26s %7.2f s%s" % (name, best, "" if out[2][1] == b"0\n" else "  FAILED " + out[1][1].decode()[-200:]),
                      flush=True)
            return 0
        if a.store:
            with tarfile.open(a.store, "w:xz", preset=9) as tar:
                for name, args, files in CASES:
                    for f, data in run(args, files, d, given):
                        info = tarfile.TarInfo(name + "/" + f)
                        info.size = len(data)
                        tar.addfile(info, io.BytesIO(data))
            return 0
        old = {}
        with tarfile.open(REFERENCE, "r:xz") as tar:
            for m in tar:
                old[m.name] = tar.extractfile(m).read()
        bad = 0
        if not hide_numpy(d):
            bad += 1
            print("FAIL numpy could not be hidden from the runs")
        # not in the reference, which has other random numbers
        out = dict(run("frame {nacl} --orient random:3 --seed 2 --pixels 151 --out @f.npy", "f.npy", d, given))
        if out["exit.txt"] != b"0\n" or npy(out["f.npy"])[0] != (151, 151):
            bad += 1
            print("FAIL frame with noise and a random orientation: %s" % out["stderr.txt"].decode()[-300:])
        for name, args, files in CASES:
            if not name.startswith(a.only):
                continue
            for f, data in run(args, files, d, given):
                wrong, moved = differ(f, old[name + "/" + f], data, "--json" in args and f == "stdout.txt")
                if wrong:
                    bad += 1
                    print("FAIL %s %s: %s" % (name, f, wrong))
                elif moved:
                    print("ok   %s %s: %d last digits moved" % (name, f, moved))
        print("%d of %d cases compared, %d failures" % (
            sum(c[0].startswith(a.only) for c in CASES), len(CASES), bad))
        return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
