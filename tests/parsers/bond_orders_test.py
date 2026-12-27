#!/usr/bin/env python3
"""The property BONDORDER (#576): from ECCE-QM's block, ORCA's Mayer table and
Gaussian 16's Mayer matrix, and its way into the Properties menu.

ORCA's distances are checked against the internal coordinates of the same
output, which the parser does not read; the .desc entries of ORCA and
Gaussian 16 are read by the job monitor itself.
"""
import os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
PARSERS = os.path.join(ROOT, "scripts", "parsers")
FIXTURES = os.path.join(HERE, "fixtures")
failures = []


def check(ok, what):
    print("%s %s" % ("ok   " if ok else "FAIL ", what))
    if not ok:
        failures.append(what)


def read(*path):
    with open(os.path.join(FIXTURES, *path), "rb") as f:
        return f.read()


def parse(script, data, *args):
    proc = subprocess.run([sys.executable, os.path.join(PARSERS, script), *args],
                          input=data, capture_output=True, timeout=60)
    check(proc.returncode == 0 and not proc.stderr, "%s runs" % script)
    return table(proc.stdout.decode())


def table(text):
    """{label: (distance, order)}, in the order printed."""
    if not text.strip():
        return {}
    match = re.fullmatch(r"key: BONDORDER\nsize:\n(\d+) 2\nrowlabels:\n(.*?)\ncolumnlabels:\n"
                         r"Distance/Angstrom Order\nvalues:\n(.*?)\nunits:\nNA\nEND\n", text, re.S)
    if not match:
        check(False, "the block's form: %r" % text[:200])
        return {}
    labels = match[2].split()
    values = [tuple(float(x) for x in line.split()) for line in match[3].splitlines()]
    check(int(match[1]) == len(labels) == len(values), "as many rows as the size says")
    return dict(zip(labels, values))


def monitor(desc, name, data):
    """What the job monitor sends for the output NAME (the job store then runs the script)."""
    work = tempfile.mkdtemp(prefix="ecce-bondorder-")
    try:
        # The BONDORDER entry alone: the other scripts have tests of their own.
        with open(os.path.join(PARSERS, desc)) as f:
            entry = re.search(r"^(?:\[\w+\])*\[BONDORDER\](?:\[\w+\])*\n.*?^\[END\]\n", f.read(), re.M | re.S)[0]
        script = re.search(r"^Script=(.*)$", entry, re.M)[1]
        for part in (script,):
            shutil.copy(os.path.join(PARSERS, part), work)
        with open(os.path.join(work, "t.desc"), "w") as f:
            f.write(entry)
        with open(os.path.join(work, name), "wb") as f:
            f.write(data)
        out = os.path.join(work, "out")
        subprocess.run([sys.executable, os.path.join(ROOT, "scripts", "eccejobmonitor"),
                        "-commType", "stdio", "-monitoringMode", "post", "-jobOutputFile", name,
                        "-parseDescriptorFile", "t.desc", "-parseTypes", "ALL", "-outputFile", out,
                        "-calcName", "p", "-logFile", os.path.join(work, "log"), "-filesToTransfer", "",
                        "-importDir", work + os.sep, "-timePauseReadLine", "1", "-timePauseJobExist", "1",
                        "-timePauseFileExist", "1", "-timePauseFileExistStat", "1"],
                       cwd=work, stdin=subprocess.DEVNULL, capture_output=True, timeout=100)
        with open(out, "rb") as f:
            return f.read().decode("utf-8", "replace").replace("\002", "\n")
    finally:
        shutil.rmtree(work, ignore_errors=True)


# --- ECCE-QM
out = read("bondorders", "oh_uhf.qmout")
block = re.search(rb"^begin bond_orders.*?^end bond_orders\n", out, re.M | re.S)[0]
check(parse("ecceqm.parse", block) == {"O1-H2": (0.97, 0.9681)}, "ECCE-QM: OH")
check(parse("ecceqm.parse", b"begin bond_orders mayer\nend bond_orders\n") == {}, "ECCE-QM: no bonds, no property")

# --- ORCA
check(parse("orca.wholeout", read("orca", "oh_uhf.out"), ".", "Energy") == {"O1-H2": (0.97, 0.9681)}, "ORCA: OH")
ethanol = read("orca", "ethanol_sym_optfreq.out")
got = parse("orca.bondorder", ethanol)
check({k: v[1] for k, v in got.items()} ==
      {"C1-C2": 0.9921, "C1-H5": 0.9812, "C1-H6": 0.9851, "C1-H7": 0.9851, "C2-O3": 0.9870,
       "C2-H8": 0.9675, "C2-H9": 0.9675, "O3-H4": 0.9505}, "ORCA: the last table of an optimisation")
check(list(got) == sorted(got, key=lambda k: [int(n) for n in re.findall(r"\d+", k)]), "sorted by atom")
internal = ethanol.decode("utf-8", "replace").rsplit("INTERNAL COORDINATES (ANGSTROEM)", 1)[1].split("\n\n")[0]
bonds = {}
for n, row in enumerate(re.findall(r"^ [A-Z][a-z]?\s+(\d+)\s+\d+\s+\d+\s+([\d.]+)", internal, re.M), 1):
    if row[0] != "0":
        bonds[(int(row[0]), n)] = float(row[1])
listed = {tuple(int(n) for n in re.findall(r"\d+", k)): v[0] for k, v in got.items()}
check(len(bonds) == 8 and all(abs(listed[k] - d) < 1e-4 for k, d in
                              ((tuple(sorted(p)), d) for p, d in bonds.items())),
      "ORCA: distances of the final geometry")
check(parse("orca.bondorder", ethanol.replace(b"Mayer bond orders", b"no")) == {}, "ORCA: no table, no property")

# --- Gaussian 16
log = read("gaussian-16", "co_pop_all.log")
check(parse("gaussian-16.wholeout", log, ".", "Energy") == {"C1-O2": (1.3751, 2.2997)}, "Gaussian 16: CO")
# A matrix wider than the page comes in blocks of columns.
wide = (b" Standard orientation:\n" + b"".join(b" %d 6 0 0.0 0.0 %d.0\n" % (i, i) for i in range(1, 9)) + b" ---\n"
        b" Atomic Valencies and Mayer Atomic Bond Orders:\n" +
        b" 1 2 3 4 5 6\n" + b"".join(b" %d C %s\n" % (i, b" ".join(
            b"1.500000" if abs(i - j) == 1 else b"0.010000" for j in range(1, 7))) for i in range(1, 9)) +
        b" 7 8\n" + b"".join(b" %d C %s\n" % (i, b" ".join(
            b"1.500000" if abs(i - j) == 1 else b"0.010000" for j in range(7, 9))) for i in range(1, 9)) +
        b" Lowdin Atomic Charges:\n")
check(parse("gaussian-16.bondorder", wide) == {"C%d-C%d" % (i, i + 1): (1.0, 1.5) for i in range(1, 8)},
      "Gaussian 16: a matrix in two blocks")

# --- through the monitor
for desc, name, data in (("orca.desc", "orca.orcaout", read("orca", "h2o_sym.out")),
                         ("gaussian-16.desc", "g16.g16out", log)):
    check(re.search(r"jmFILE\0prop\0[\w\]\[]*BONDORDER[\w\]\[]*\0[^\0]*\0" + re.escape(name), monitor(desc, name, data)), "%s: the monitor sends it" % desc)
with open(os.path.join(PARSERS, "ecceqm.desc")) as f:
    entry = re.search(r"^\[BONDORDER\]\n(.*?)^\[END\]", f.read(), re.M | re.S)[1]
begin = re.search(r"^Begin=(.*)$", entry, re.M)[1]
check(len(re.findall(begin, out.decode(), re.M)) == 1, "ecceqm.desc finds the block")

# --- the panel
config = os.path.join(ROOT, "data", "client", "config")
with open(os.path.join(config, "properties"), encoding="utf-8") as f:
    check(re.search(r"^Charge\t+Mayer Bond Orders\t+BONDORDER\t+NA\t+PropTable<", f.read(), re.M), "the key is known")
with open(os.path.join(config, "PropertyPanelDescriptor.xml"), encoding="utf-8") as f:
    check(re.search(r"<name>Bond Orders</name>\s*<group>Population analysis</group>\s*<class>BondOrderPanel</class>(?:(?!</Prop).)*"
                    r'"BONDORDER"', f.read(), re.S), "the panel claims it")

sys.exit(1 if failures else 0)
