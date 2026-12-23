#!/usr/bin/env python3
"""An imported MOPAC run's <job>.mgf, beside <job>.out, is sent for the
File= parse (mopac.mgf) under its own name, from the import directory, which
need not be the monitor's working directory (an installed example is not);
and that parse yields SLATERBASIS, which the MO composition needs.  Runs the
real scripts/eccejobmonitor and scripts/parsers/mopac.mgf on the bundled
example.  The full path (import into the data server) is checked by
tests/apps/examples_test.py with the example's Props.

A File= entry that names the code's own standard output reads the imported
output, whatever its name; both monitors.
"""
import gzip
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
EX = os.path.join(ROOT, "data", "client", "examples", "getting-started", "mopac-ammonia") + "/"

with tempfile.TemporaryDirectory() as work:
    os.symlink(EX + "ammonia.out", os.path.join(work, "ammonia.out"))
    res = os.path.join(work, "x.res")
    subprocess.run(
        [sys.executable, os.path.join(ROOT, "scripts", "eccejobmonitor"),
         "-commType", "stdio", "-monitoringMode", "post",
         "-jobOutputFile", "ammonia.out", "-parseDescriptorFile",
         os.path.join(ROOT, "scripts", "parsers", "mopac.desc"),
         "-parseTypes", "all", "-outputFile", res, "-calcName", "ammonia",
         "-logFile", os.path.join(work, "m.log"), "-filesToTransfer", "",
         "-importDir", EX], cwd=work, stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    sent = b"ammonia.mgf" in open(res, "rb").read()
    ok = not os.path.exists(os.path.join(work, "mopac.mgf"))
    out = subprocess.run(
        [sys.executable, os.path.join(ROOT, "scripts", "parsers", "mopac.mgf")],
        stdin=open(EX + "ammonia.mgf"), stdout=subprocess.PIPE, text=True,
        check=True).stdout
    slater = "key: SLATERBASIS" in out

results = [("nothing written into the working directory", ok),
           ("ammonia.mgf sent for the File= parse", sent),
           ("SLATERBASIS parsed", slater)]


def primary_names(code):
    """The names Launch.C writes to the monitor's configuration."""
    text = open(os.path.join(ROOT, "data", "client", "cap", code + ".edml")).read()
    return " ".join(re.findall(r'<Output type="primary"[^>]*>([^<]+)<', text))


def file_messages(monitor, folder, out, desc, names, out2=None):
    """[(kind, parse type, file)] the monitor sends for an import."""
    with tempfile.TemporaryDirectory() as work:
        res = os.path.join(work, "x.res")
        os.symlink(os.path.join(folder, out), os.path.join(work, out))
        interp = "perl" if monitor.endswith(".pl") else sys.executable
        subprocess.run(
            [interp, os.path.join(ROOT, "scripts", monitor),
             "-commType", "stdio", "-monitoringMode", "post",
             "-jobOutputFile", out, "-jobOutputFile2", out2 or out,
             "-parseDescriptorFile", os.path.join(ROOT, "scripts", "parsers", desc),
             "-parseTypes", "all", "-outputFile", res, "-calcName", "x",
             "-logFile", os.path.join(work, "m.log"), "-filesToTransfer", "",
             "-standardOutputNames", names, "-importDir", folder + "/"],
            cwd=work, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL, check=True)
        data = open(res, "rb").read().decode("latin-1")
    return re.findall(r"(prop|jof)\0([^\0]*)\0\d+:\d+\0([\w.-]+)", data)


EXAMPLES = os.path.join(ROOT, "data", "client", "examples")
with tempfile.TemporaryDirectory() as folder:
    with gzip.open(os.path.join(EXAMPLES, "test", "na-geometries", "orca-na_4_2",
                                "na_4_2_orca.out.gz")) as src, \
            open(os.path.join(folder, "na_4_2_orca.out"), "wb") as dst:
        shutil.copyfileobj(src, dst)
    # Another run's output beside it, under the name a run gives: not read.
    with open(os.path.join(folder, "orca.orcaout"), "w") as other:
        other.write("another run\n")
    for name in ("methane.eprint", "methane.out"):
        shutil.copy(os.path.join(EXAMPLES, "getting-started", "nwchem-methane", name), folder)
    for monitor in ("eccejobmonitor", "eccejobmonitor.pl"):
        if monitor.endswith(".pl") and not shutil.which("perl"):
            print("SKIP " + monitor + ": no perl")
            continue
        for label, desc, code, out, out2, key in (
                ("ORCA", "orca.desc", "ORCA", "na_4_2_orca.out", None, "BONDORDER"),
                ("NWChem", "nwchem.desc", "NWChem", "methane.eprint", "methane.out", "EGIBBS")):
            msgs = file_messages(monitor, folder, out, desc, primary_names(code), out2)
            props = [m for m in msgs if m[0] == "prop" and key in m[1].upper()]
            results.append(("%s: %s reads the imported %s output %s"
                            % (monitor, key, label, props),
                            [m[2] for m in props] == [out2 or out]))

    with open(os.path.join(folder, "na_4_2_orca.out"), "rb") as src:
        text = subprocess.run(
            [sys.executable, os.path.join(ROOT, "scripts", "parsers", "orca.wholeout"),
             ".", "GeoVib", "DFT", "B3LYP", "0"], stdin=src,
            stdout=subprocess.PIPE, check=True).stdout.decode()
    results.append(("BONDORDER parsed, and no scan results of a run without a scan",
                    re.findall(r"^key: (\S+)", text, re.M) == ["BONDORDER"]))

# An imported scan: orbitals for each point of the scan, not one set.
scan = os.path.join(EXAMPLES, "computational", "h2-dissociation", "orca-h2_rhf_scan",
                    "h2_rhf_scan.out.gz")
with gzip.open(scan) as src:
    data = src.read()
text = subprocess.run(
    [sys.executable, os.path.join(ROOT, "scripts", "parsers", "orca.wholeout"),
     ".", "Geometry", "SCF", "RHF", "0"], input=data,
    stdout=subprocess.PIPE, check=True).stdout.decode()
points = data.count(b"RELAXED SURFACE SCAN STEP")
results.append(("orbitals for each of the %d scan points" % points,
                points > 1 and text.count("key: PTMO\n") == points
                and text.count("key: PTORB\n") == points))

for what, good in results:
    print(("PASS " if good else "FAIL ") + what)
sys.exit(0 if all(good for _, good in results) else 1)
