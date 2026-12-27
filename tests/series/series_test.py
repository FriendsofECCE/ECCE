#!/usr/bin/env python3
"""ecce-series (#621): one template, several structures, one calculation each.

An ORCA template and three xyz files (neutral, charged, triplet) give three
calculations with the template's theory and basis, each with its own
geometry (to 1e-10 A), charge and multiplicity and a deck that names them.
The same for a Gaussian-16 and an ECCE-QM template with a methane, whose
carbon the template's basis set was never assigned: the basis is rebuilt
from the template's basis name.  The data folder is a temporary one; no
GUI.

    tests/series/series_test.py [--home DIR] [--wrappers DIR]

Exit status 77 (CTest SKIP) without an install.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
FIX = os.path.join(REPO, "tests", "apps", "fixtures")
PROJECT_META = os.path.join(REPO, "tools", "screenshots", "data", "project.ecce-meta")

failures = []


def check(ok, what):
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


WATER = ("O  0.0000000000  0.0000000000  0.1173012345\n"
         "H  0.0000000000  0.7572012345 -0.4692012345\n"
         "H  0.0000000000 -0.7572012345 -0.4692012345\n")
OH = "O  -0.1424508249 -0.3920677660  1.9715694506\nH  -0.1424508249 -0.3920677660  2.9415694506\n"
O2 = "O  0.0000000000  0.0000000000  0.0000000000\nO  0.0000000000  0.0000000000  1.2071569451\n"
CH4 = ("C 0.000000 0.000000 0.000000\nH 0.629118 0.629118 0.629118\n"
       "H -0.629118 -0.629118 0.629118\nH -0.629118 0.629118 -0.629118\n"
       "H 0.629118 -0.629118 -0.629118\n")
SETS = {
    "orca": (os.path.join(FIX, "calc-orca-water-ccpvdz"), ".orcain",
             [("w1", WATER, "", 0, 1), ("ohm", OH, "charge=-1 mult=1", -1, 1),
              ("o2t", O2, "mult=3", 0, 3)]),
    "g16": (os.path.join(FIX, "calc-polar-h2o-g16"), ".g16in",
            [("w1", WATER, "", 0, 1), ("ch4", CH4, "", 0, 1),
             ("o2t", O2, "mult=3", 0, 3)]),
    "ecceqm": (os.path.join(REPO, "tests", "ecceqm", "fixtures", "h2o-geometry"),
               ".qmin", [("w1", WATER, "", 0, 1), ("ch4", CH4, "", 0, 1),
                         ("ohm", OH, "charge=-1", -1, 1)]),
}


def atoms(text):
    out = []
    for line in text.splitlines():
        p = line.split()
        if len(p) == 4 and re.match(r"^[A-Z][a-z]?$", p[0]):
            try:
                out.append((p[0], [float(x) for x in p[1:]]))
            except ValueError:
                pass
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--home", default=os.environ.get("ECCE_TEST_HOME",
                    os.path.join(REPO, ".inst", "ecce")))
    ap.add_argument("--wrappers", default=os.environ.get("ECCE_TEST_WRAPPERS",
                    os.path.join(REPO, ".inst", "bin")))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    exe = os.path.join(args.wrappers, "ecce-series")
    if not os.access(exe, os.X_OK):
        print("SKIP: %s is not installed" % exe)
        return 77
    work = tempfile.mkdtemp(prefix="ecce-series-")
    try:
        home = os.path.join(work, "home")
        data = os.path.join(work, "data")
        project = os.path.join(data, "users", "local", "p")
        os.makedirs(home)
        os.makedirs(project)
        shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
        env = dict(os.environ, HOME=home, ECCE_REALUSERHOME=home, ECCE_LOCAL_DATA=data,
                   ECCE_HOME=args.home)
        env.pop("ECCE_REMOTE_SERVER", None)
        env.pop("ECCE_SESSION_ID", None)

        def fukui(code, tpl, ext):
            """--fukui: the two ions of a finished calculation (#802)."""
            r = subprocess.run([exe, "--fukui", tpl], env=env,
                               capture_output=True, text=True, timeout=300)
            print(r.stdout + r.stderr)
            check(r.returncode == 0, "%s: --fukui exits 0 (%d)" % (code, r.returncode))
            check(r.stdout.count("multiplicity 2 (doublet)") == 2 and
                  "charge -1" in r.stdout and "charge +1" in r.stdout,
                  "%s: the report names the charges and doublets" % code)
            for suffix, charge in (("_electron_added", -1), ("_electron_removed", 1)):
                ion = tpl + suffix
                meta = open(os.path.join(ion, ".ecce-meta"), errors="replace").read() \
                    if os.path.isdir(ion) else ""
                check(re.search(r"ecce:state\t\tReady", meta) is not None,
                      "%s: Ready" % os.path.basename(ion))
                inp = os.path.join(ion, "Inputs")
                decks = [f for f in os.listdir(inp) if f.endswith(ext)] \
                    if os.path.isdir(inp) else []
                deck = open(os.path.join(inp, decks[0]), errors="replace").read() \
                    if decks else ""
                check(bool(deck), "%s: a deck was generated" % os.path.basename(ion))
                if code == "orca":
                    check(re.search(r"(?m)^\s*\*\s*xyz\s+%d\s+2" % charge, deck) is not None,
                          "%s: charge %d and a doublet in the deck" % (os.path.basename(ion), charge))
                if code == "g16":
                    check(re.search(r"(?m)^\s*%d[ ,]+2\s*(!.*)?$" % charge, deck) is not None,
                          "%s: charge %d and a doublet in the deck" % (os.path.basename(ion), charge))
                check(not re.search(r"(?i)\bopt\b", deck),
                      "%s: no optimisation" % os.path.basename(ion))
            r = subprocess.run([exe, "--fukui", tpl], env=env,
                               capture_output=True, text=True, timeout=300)
            check(r.returncode == 1 and r.stdout.count("exists in the folder") == 2,
                  "%s: a second --fukui overwrites nothing" % code)
            r = subprocess.run([exe, "--fukui", tpl + "_electron_added"], env=env,
                               capture_output=True, text=True, timeout=300)
            check(r.returncode == 1 and "not finished" in r.stdout,
                  "%s: --fukui refuses an unfinished calculation" % code)

        for code, (source, ext, cases) in SETS.items():
            print(code)
            tpl = os.path.join(project, "tpl-" + code)
            shutil.copytree(source, tpl, symlinks=True)
            if code == "orca":
                with open(os.path.join(tpl, "Parameters", "GeomConstraintModel.gcst"), "w") as h:
                    h.write("<GeomConstraintModel>\n<Constraint type=\"bond\">\n"
                            "  <Group>0 1</Group>\n  <Value>0.96</Value>\n</Constraint>\n"
                            "</GeomConstraintModel>\n")
            # git does not keep the empty Inputs folder of a stored calculation
            os.makedirs(os.path.join(tpl, "Inputs"), exist_ok=True)
            folder = os.path.join(project, "series-" + code)
            os.makedirs(folder)
            shutil.copy(PROJECT_META, os.path.join(folder, ".ecce-meta"))
            files = []
            for name, body, comment, _, _ in cases:
                path = os.path.join(work, code + "-" + name + ".xyz")
                with open(path, "w") as h:
                    h.write("%d\n%s\n%s" % (len(atoms(body)), comment, body))
                files.append(path)
            r = subprocess.run([exe, tpl, folder] + files, env=env,
                               capture_output=True, text=True, timeout=300)
            print(r.stdout + r.stderr)
            check(r.returncode == 0, "%s: ecce-series exits 0 (%d)" % (code, r.returncode))
            tdeck = ""
            tin = os.path.join(tpl, "Inputs")
            if os.path.isdir(tin):
                tdeck = " ".join(open(os.path.join(tin, f), errors="replace").read()
                                 for f in os.listdir(tin))
            fukui(code, tpl, ext)
            for name, body, _, charge, mult in cases:
                calcname = code + "-" + name
                calc = os.path.join(folder, calcname)
                check(os.path.isdir(calc), "%s: the calculation exists" % calcname)
                meta = open(os.path.join(calc, ".ecce-meta"), errors="replace").read() \
                    if os.path.isdir(calc) else ""
                check(re.search(r"ecce:state\t\tReady", meta) is not None,
                      "%s: Ready" % calcname)
                inp = os.path.join(calc, "Inputs")
                decks = [f for f in os.listdir(inp) if f.endswith(ext)] \
                    if os.path.isdir(inp) else []
                deck = open(os.path.join(inp, decks[0]), errors="replace").read() \
                    if decks else ""
                check(bool(deck), "%s: a deck was generated" % calcname)
                if code == "orca":
                    check(not os.path.exists(os.path.join(calc, "Parameters",
                                                          "GeomConstraintModel.gcst")),
                          "%s: no geometry constraints carried" % calcname)
                    check(not re.search(r"(?i)%geom|constraints|\bC\s*\{|\bB\s+\d", deck),
                          "%s: no constraint block in the deck" % calcname)
                    check("not carried" in r.stdout, "the report says constraints were left out")
                # only some codes write the calculation's name into the deck
                if code == "g16":
                    check(calcname in deck, "%s: the deck names the calculation" % calcname)
                got, want = atoms(deck), atoms(body)
                check(len(got) == len(want) and all(
                    g[0] == w[0] and all(abs(a - b) < 1e-10 for a, b in zip(g[1], w[1]))
                    for g, w in zip(got, want)),
                    "%s: the deck's geometry is the xyz file's to 1e-10 A" % calcname)
                # charge and multiplicity as each code writes them
                if code == "orca":
                    check(re.search(r"\*\s*xyz\s+%d\s+%d\b" % (charge, mult), deck) is not None,
                          "%s: charge %d, multiplicity %d in the deck" % (calcname, charge, mult))
                elif code == "g16":
                    check(re.search(r"^\s*%d\s+%d\s*(!.*)?$" % (charge, mult), deck, re.M) is not None,
                          "%s: charge %d, multiplicity %d in the deck" % (calcname, charge, mult))
                else:
                    check(re.search(r"charge\s+%d\b" % charge, deck, re.I) is not None or
                          charge == 0, "%s: charge %d in the deck" % (calcname, charge))
            # the template's theory and basis: the deck's method line is the template's
            if tdeck:
                words = [w for w in re.findall(r"[A-Za-z0-9()+*/-]{4,}", tdeck)
                         if re.search(r"(?i)b3lyp|hf|dz|def2|pvdz|svp|631|6-31|pbe", w)]
                for name, body, _, _, _ in cases:
                    inp = os.path.join(folder, code + "-" + name, "Inputs")
                    text = " ".join(open(os.path.join(inp, f), errors="replace").read()
                                    for f in os.listdir(inp)) if os.path.isdir(inp) else ""
                    check(all(w in text for w in set(words)),
                          "%s-%s: the template's method and basis words %s are in the deck"
                          % (code, name, sorted(set(words))[:4]))
        # a multiplicity that does not fit is refused, nothing made
        bad = os.path.join(work, "bad.xyz")
        open(bad, "w").write("2\nmult=2\nO 0 0 0\nO 0 0 1.2\n")
        r = subprocess.run([exe, os.path.join(project, "tpl-orca"),
                            os.path.join(project, "series-orca"), bad], env=env,
                           capture_output=True, text=True, timeout=300)
        check(r.returncode == 1 and "not made" in r.stdout and
              not os.path.exists(os.path.join(project, "series-orca", "bad")),
              "a doublet O2 is refused")
        # basis=: sets per element, as the editor's Basis Set Tool stores them (#856)
        tplg = os.path.join(project, "tpl-g16")
        fb = os.path.join(project, "series-basis")
        os.makedirs(fb)
        shutil.copy(PROJECT_META, os.path.join(fb, ".ecce-meta"))
        wxyz = os.path.join(work, "bw.xyz")
        open(wxyz, "w").write("3\n\n" + WATER)
        r = subprocess.run([exe, "basis=o:cc-pvdz,*:6-31g**", tplg, fb, wxyz], env=env,
                           capture_output=True, text=True, timeout=300)
        print(r.stdout + r.stderr)
        check(r.returncode == 0, "basis=O:cc-pvdz,*:6-31g** is accepted (%d)" % r.returncode)
        inp = os.path.join(fb, "bw", "Inputs")
        text = " ".join(open(os.path.join(inp, f), errors="replace").read()
                        for f in os.listdir(inp)).lower() if os.path.isdir(inp) else ""
        # Sets of a mixed basis go into the deck as exponents, an element a block.
        block = {el: [float(v) for v in re.findall(r"(?m)^ +(\d+\.\d+) ", body)]
                 for el, body in re.findall(r"(?ms)^ *([a-z]+) +0 *\n(.*?)\*\*\*\*", text)}
        check(set(block) == {"o", "h"} and
              11720.0 in block["o"] and 1.185 in block["o"] and 5484.6717 not in block["o"] and
              18.731137 in block["h"] and 1.1 in block["h"] and 13.01 not in block["h"],
              "the deck has cc-pVDZ on O and 6-31G** on H: %s" % block)
        stored = os.path.join(fb, "bw", "Parameters", "BasisSet.ecce_basisset")
        named = re.findall(r'<Group Tag="(\w+)" Name="([^"]+)"', open(stored).read()) \
            if os.path.exists(stored) else []
        check(sorted(named) == [("H", "6-31G**"), ("O", "cc-pVDZ")],
              "both sets are stored by name: %s" % named)
        for spec, words in (("O:cc-pvd,*:6-31g**", ("cc-pVDZ", "No basis set called cc-pvd")),
                            ("Hg:6-31g**", ("Hg is not in this chemical system",)),
                            ("O6-31g**", ("ELEMENT:SET",))):
            bx = os.path.join(work, "bad%d.xyz" % len(spec))
            open(bx, "w").write("3\n\n" + WATER)
            r = subprocess.run([exe, "basis=" + spec, tplg, fb, bx], env=env,
                               capture_output=True, text=True, timeout=300)
            check(r.returncode == 1 and all(w in r.stdout for w in words) and
                  r.stdout.count("\n") == 1,
                  "basis=%s is refused with one line naming %s" % (spec, words))
        # set=KEY:VALUE changes a stored setting of the template in every new one.
        fs = os.path.join(project, "series-set")
        os.makedirs(fs)
        shutil.copy(PROJECT_META, os.path.join(fs, ".ecce-meta"))
        sxyz = os.path.join(work, "sw.xyz")
        open(sxyz, "w").write("3\n\n" + WATER)
        r = subprocess.run([exe, "set=ES.Theory.SCF.Memory:1", "set=ES.Theory.SCF.MemorySize:3",
                            tplg, fs, sxyz], env=env, capture_output=True, text=True, timeout=300)
        print(r.stdout + r.stderr)
        inp = os.path.join(fs, "sw", "Inputs")
        text = " ".join(open(os.path.join(inp, f), errors="replace").read()
                        for f in os.listdir(inp)) if os.path.isdir(inp) else ""
        check(r.returncode == 0 and re.search(r"(?mi)^%mem=3GB$", text) is not None,
              "set= turns the memory on at 3 GB in the deck (%d)" % r.returncode)
        stored = open(os.path.join(fs, "sw", "Parameters", "SetupParams")).read() \
            if os.path.exists(os.path.join(fs, "sw", "Parameters", "SetupParams")) else ""
        check("ES.Theory.SCF.MemorySize|3|" in stored, "the new calculation stores the setting")
        r = subprocess.run([exe, "set=ES.Theory.SCF.NoSuchKey:1", tplg, fs, os.path.join(work, "sx.xyz")],
                           env=env, capture_output=True, text=True, timeout=300)
        check(r.returncode == 1 and "ES.Theory.SCF.NoSuchKey" in r.stdout and
              "ES.Theory.SCF.MemorySize" in r.stdout and not os.path.exists(os.path.join(fs, "sx")),
              "an unknown key is refused with the template's keys")
        r = subprocess.run([exe, "set=nocolon", tplg, fs, sxyz], env=env,
                           capture_output=True, text=True, timeout=300)
        check(r.returncode == 64, "set= without KEY:VALUE is a usage error (%d)" % r.returncode)
    finally:
        if not args.keep:
            shutil.rmtree(work, ignore_errors=True)
    print("FAIL: %d" % len(failures) if failures else "PASS")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
