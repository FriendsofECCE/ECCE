#!/usr/bin/env python3
"""The spring lab calculations open in the Viewer and show their numbers.

    tests/apps/springlabs_open_test.py [--keep] [--report FILE]   (ECCE_TEST_HOME, ECCE_TEST_WRAPPERS)

The spring QM project (Gaussian 16 and ORCA, exercises 1-3) and the MD
umbrella lab (GROMACS) were run once and kept as an ECCE project; a student
opens such calculations and reads them.  The project is copied into an
isolated local data folder and every calculation that ran is opened in a
Viewer tab (the Organizer's `start CalculationViewer`, as genchem_open_test
does).  Per calculation:

  - the tab is up within OPEN_LIMIT s, the structure is drawn (`drawn`);
  - every row of the Properties list opens, each within ROW_LIMIT s, and
    what its panel shows is dumped (`rows`, `tablecopy`, the exports of the
    MO, spectrum, IRC, scan, pull, umbrella and MD Analysis panels);
  - three numbers read from the code's own output (.g16out, .orcaout,
    gromacs.gmxlog, .gro) equal the stored property, and appear among what
    the panels show (in any of ECCE's energy units);
  - no script line fails, the log has no error, assertion or crash line, and
    the tab closes without a question.

A number that matches the property but is not found in a dump is reported
as "not seen" (the panel may show it rounded or in a form the dump does
not give); it does not fail the test.  Opening slower than WARN_LIMIT s is
reported as slow.

ECCE_SPRINGLABS_DIR: the project folder (default ~/ecce-testdata/springcourse
of the real user); exit 77 without it, an install or Xvfb.
ECCE_SPRINGLABS_ONLY=<regex> takes the calculations whose path matches; by
default only a few of the 39 umbrella windows are opened (MD_WINDOWS), the
rest are there for WHAM.
"""
import argparse
import os
import pwd
import re
import shutil
import sys
import tempfile
import time
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "releaseround"))

import run_tests             # noqa: E402
import run_round as rr       # noqa: E402
import genchem_open_test as go   # noqa: E402

SKIP = 77
PROJECT = "springcourse"
DEFAULT_SRC = os.path.join(pwd.getpwuid(os.getuid()).pw_dir, "ecce-testdata", PROJECT)
OPEN_LIMIT = float(os.environ.get("ECCE_SPRINGLABS_OPEN_LIMIT", "30"))
ROW_LIMIT = float(os.environ.get("ECCE_SPRINGLABS_ROW_LIMIT", "30"))
WARN_LIMIT = 10.0
# Umbrella windows opened by default; the others only feed WHAM.
MD_WINDOWS = re.compile(r"Dynamics-w\d\d(-eq|-10ns|_r\d+)?$")
MD_OPEN = re.compile(r"Dynamics-w(01|01-eq|20|39)$")
# MD Analysis runs gmx; on these calculations only (a few minutes each).
GMXA_ON = re.compile(r"/(Equilibrate|Dynamics-w20)$")
GMXA_KINDS = ("energy", "density", "rms", "rdf")
MO_WAIT = 6000
# Outcomes of the dump commands on panels that have no such table: not faults.
DUMP_MISS = re.compile(r"^(rows|tablecopy) .*: no (key/value panel|table in panel) ")

HARTREE = {"Hartree": 1.0, "kcal/mol": 627.5095, "kJ/mol": 2625.4996, "eV": 27.211386}
KCAL = {"kcal/mol": 1.0, "kJ/mol": 4.184, "Hartree": 1 / 627.5095, "eV": 0.0433641}
KJ = {"kJ/mol": 1.0, "kcal/mol": 1 / 4.184, "Hartree": 1 / 2625.4996, "eV": 0.0103643}
ONE = {"": 1.0}

failures = []
results = []


def fail(what, detail=""):
    failures.append(what)
    print("FAIL  %s%s" % (what, ("\n      " + detail.replace("\n", "\n      "))
                          if detail else ""), flush=True)


# ---- reading the stored calculation ---------------------------------------

def read(path):
    try:
        with open(path, errors="replace") as h:
            return h.read()
    except OSError:
        return ""


def meta(calc, key):
    found = re.findall(r"ecce:%s\t+([^\n]*)" % key, read(os.path.join(calc, ".ecce-meta")))
    return found[-1].strip() if found else ""


def props(calc):
    d = os.path.join(calc, "Props")
    return tuple(sorted(p for p in os.listdir(d) if not p.startswith("."))) \
        if os.path.isdir(d) else ()


NUM = re.compile(r"[-+]?(?:\d+\.\d*|\.\d+|\d+)(?:[eEdD][-+]?\d+)?")


def floats(text):
    out = []
    for m in NUM.findall(text):
        try:
            out.append(float(m.replace("D", "e").replace("d", "e")))
        except ValueError:
            pass
    return out


def prop(calc, name):
    """The numbers of a stored property (its element text, tags dropped)."""
    text = read(os.path.join(calc, "Props", name))
    if not text:
        return None
    body = re.sub(r"<\?xml[^>]*>", " ", text)
    body = re.sub(r"<[^>]*>", " ", body)
    return floats(body)


def output(calc, *exts):
    d = os.path.join(calc, "Outputs")
    for ext in exts:
        for f in sorted(os.listdir(d)) if os.path.isdir(d) else ():
            if f.endswith(ext):
                return os.path.join(d, f)
    return None


def lastFloat(pattern, text, group=1):
    found = re.findall(pattern, text, re.M)
    if not found:
        return None
    v = found[-1]
    if isinstance(v, tuple):
        v = v[group - 1]
    try:
        return float(v.replace("D", "e"))
    except ValueError:
        return None


def firstRowsAfter(text, header, count, col, skip=0):
    """Numbers in column col of the count rows after the last header."""
    at = text.rfind(header)
    if at < 0:
        return []
    lines = text[at:].splitlines()[1 + skip:]
    out = []
    for l in lines:
        f = l.split()
        if len(f) > col:
            try:
                out.append(float(f[col]))
            except ValueError:
                if out:
                    break
                continue
        elif out:
            break
        if len(out) >= count:
            break
    return out


# A check: (what, value from the output, property name, index into the
# property (None: any element), units map, tolerance in the first unit).

def g16Checks(calc):
    path = output(calc, ".g16out", ".log")
    text = read(path) if path else ""
    checks = []
    if not text:
        return checks, "no .g16out"
    if "Counterpoise corrected energy" in text:
        checks.append(("counterpoise corrected energy",
                       lastFloat(r"Counterpoise corrected energy =\s+(-?\d+\.\d+)", text),
                       "TE", None, HARTREE, 2e-5))
        checks.append(("BSSE energy", lastFloat(r"BSSE energy =\s+(-?\d+\.\d+)", text),
                       "EBSSE", None, HARTREE, 2e-5))
        checks.append(("complexation energy (corrected)",
                       lastFloat(r"complexation energy =\s+(-?\d+\.\d+) kcal/mole \(corrected\)", text),
                       "EINTCP", None, KCAL, 0.02))
        return checks, path
    checks.append(("last SCF energy",
                   lastFloat(r"SCF Done:\s+E\(\S+\)\s+=\s+(-?\d+\.\d+)", text),
                   "ESCF", -1, HARTREE, 2e-5))
    at = text.rfind("Harmonic frequencies (cm**-1)")
    if at >= 0:
        fr = floats(" ".join(re.findall(r"Frequencies --(.*)", text[at:])))[:3]
        for i, v in enumerate(fr[:2]):
            checks.append(("frequency %d (cm-1)" % (i + 1), v, "VIBFREQ", i, ONE, 0.05))
        ram = floats(" ".join(re.findall(r"Raman Activ --(.*)", text[at:])))[:1]
        if ram:
            checks.append(("Raman activity of mode 1", ram[0], "VIBRAM", 0, ONE, 0.01))
    if "Summary of Natural Population Analysis" in text:
        npa = firstRowsAfter(text, "Summary of Natural Population Analysis", 1, 2, skip=5)
        if npa:
            checks.append(("natural charge of atom 1", npa[0], "NPA", None, ONE, 2e-4))
    if "IRCENERGY" in props(calc):
        pts = set(re.findall(r"Point Number:\s+(\d+)\s+Path Number:\s+(\d+)", text))
        checks.append(("IRC points (Point/Path pairs in the output)", float(len(pts)),
                       "IRCENERGY", "count", ONE, 1.5))
    if "SCANENERGY" in props(calc):
        checks.append(("scan points (stationary points found)",
                       float(len(re.findall(r"-- Stationary point found", text))),
                       "SCANENERGY", "count", ONE, 0.5))
    mull = firstRowsAfter(text, "Mulliken charges:", 1, 2, skip=1)
    if mull:
        checks.append(("Mulliken charge of atom 1", mull[0], "MULLIKEN", 0, ONE, 2e-4))
    return checks[:4], path


def orcaChecks(calc):
    path = output(calc, ".orcaout", ".out")
    text = read(path) if path else ""
    checks = []
    if not text:
        return checks, "no .orcaout"
    e = lastFloat(r"FINAL SINGLE POINT ENERGY\s+(-?\d+\.\d+)", text)
    checks.append(("final single point energy", e, "TE" if "TE" in props(calc) else "ESCF",
                   -1, HARTREE, 2e-5))
    at = text.rfind("VIBRATIONAL FREQUENCIES")
    if at >= 0:
        fr = [float(v) for v in re.findall(r"^\s*\d+:\s+(-?\d+\.\d+) cm\*\*-1",
                                          text[at:at + 20000], re.M)]
        fr = [v for v in fr if abs(v) > 1e-3][:2]
        for i, v in enumerate(fr):
            checks.append(("frequency %d (cm-1)" % (i + 1), v, "VIBFREQ", None, ONE, 0.05))
    mull = firstRowsAfter(text, "MULLIKEN ATOMIC CHARGES", 1, 3, skip=1)
    if mull:
        checks.append(("Mulliken charge of atom 1", mull[0], "MULLIKEN", 0, ONE, 2e-4))
    if "IRCENERGY" in props(calc):
        n = len(re.findall(r"^\s+\d+\s+-?\d+\.\d+\s+-?\d+\.\d+\s+-?\d+\.\d+\s+-?\d+\.\d+",
                           text[text.rfind("IRC PATH SUMMARY"):], re.M)) \
            if "IRC PATH SUMMARY" in text else 0
        if n:
            checks.append(("IRC points (path summary)", float(n), "IRCENERGY", "count", ONE, 0.5))
    if "SCANENERGY" in props(calc):
        checks.append(("scan points (optimisations converged)",
                       float(len(re.findall(r"THE OPTIMIZATION HAS CONVERGED", text))),
                       "SCANENERGY", "count", ONE, 0.5))
    return checks[:4], path


def gmxAverages(text):
    at = text.rfind("A V E R A G E S")
    if at < 0:
        return {}
    block = text[at:].split("Box-X")[0].split("Total Virial")[0]
    names, vals = [], {}
    for l in block.splitlines():
        if re.match(r"^\s+[-+]?\d\.\d+e[-+]\d+", l):
            nums = floats(l)
            for n, v in zip(names, nums):
                vals[n] = v
        elif l.strip() and not l.strip().startswith(("<", "Statistics", "Energies")):
            # names are 15 characters wide, right-aligned
            names = [l[i:i + 15].strip() for i in range(0, len(l), 15) if l[i:i + 15].strip()]
    return vals


def gmxChecks(calc):
    log = output(calc, ".gmxlog")
    text = read(log) if log else ""
    checks = []
    av = gmxAverages(text)
    if av:
        for name, p, tol in (("Potential", "MDPEAVG", 1.0), ("Temperature", "MDTEMPAVG", 0.01),
                             ("Kinetic En.", "MDKEAVG", 1.0), ("Pressure (bar)", "MDPRESAVG", 0.01)):
            if name in av and p in props(calc):
                checks.append(("average %s" % name, av[name], p, None, KJ if "En" in name or
                               name == "Potential" else ONE, tol))
    elif "FMAX" in props(calc):
        checks.append(("final potential energy",
                       lastFloat(r"Potential Energy\s+=\s+(-?\d\.\d+e[-+]\d+)", text),
                       "TE", -1, KJ, 1.0))
        checks.append(("maximum force", lastFloat(r"Maximum force\s+=\s+(\d\.\d+e[-+]\d+)", text),
                       "FMAX", None, ONE, 0.01))
    if "NATOMS" in props(calc):
        gro = output(calc, "Prepare.gro", ".gro")
        lines = read(gro).splitlines() if gro else []
        if len(lines) > 2:
            checks.append(("atoms in the .gro", float(lines[1].split()[0]), "NATOMS", None, ONE, 0.5))
            checks.append(("waters in the .gro (OW atoms)",
                           float(sum(1 for l in lines[2:-1] if l[10:15].strip() == "OW")),
                           "NWATERS", None, ONE, 0.5))
            box = floats(lines[-1])
            if box:
                checks.append(("box a (nm, .gro)", box[0], "BOXA", None,
                               {"nm": 1.0, "Angstrom": 10.0}, 1e-3))
    if "PULLDIST" in props(calc):
        x = output(calc, "pullx.xvg")
        n = sum(1 for l in read(x).splitlines() if l.strip() and l[0] not in "#@") if x else 0
        checks.append(("pull frames (pullx.xvg rows)", float(n), "PULLDIST", "count", ONE, 0.5))
    return checks[:4], log or "no gromacs.gmxlog"


def matches(a, b, units, tol):
    """(matched, unit) for a value in the first unit against b in any."""
    for unit, f in units.items():
        if abs(a * f - b) <= tol * max(1.0, abs(f)):
            return True, unit
    return False, None


def spot(calc, checks, shown):
    """[(what, out, stored, seen, verdict)]"""
    rows = []
    for what, v, pname, idx, units, tol in checks:
        if v is None:
            rows.append((what, None, None, None, "not in the output"))
            continue
        pv = prop(calc, pname)
        if pv is None:
            rows.append((what, v, None, None, "no property %s" % pname))
            continue
        if idx == "count":
            stored = float(len(pv))
            ok = abs(stored - v) <= tol
            rows.append((what, v, stored, None, "ok" if ok else "MISMATCH %s has %d"
                         % (pname, len(pv))))
            continue
        cands = pv if idx is None else ([pv[idx]] if -len(pv) <= idx < len(pv) else [])
        hit = [(c, u) for c in cands for ok, u in [matches(v, c, units, tol)] if ok]
        stored = hit[0][0] if hit else (cands[0] if cands else None)
        seen = any(matches(v, s, units, max(tol, abs(v) * 2e-6))[0] or
                   matches(v, s, units, tol * 10)[0] for s in shown)
        if not hit:
            rows.append((what, v, stored, seen, "MISMATCH with %s" % pname))
        else:
            rows.append((what, v, stored, seen, "ok" + ("" if seen else " (not seen)")))
    return rows


# ---- the Viewer ------------------------------------------------------------

class Opener(go.Opener):

    def view(self, calc, rows):
        """One Viewer tab on calc: (listed rows, problems, notes, shown
        numbers, open seconds, row times)."""
        org = self.organizer()
        if org is None:
            return None, ["no Organizer"], [], [], 0, []
        self.count += 1
        self.n += 1
        n, work = self.n, org.work
        sig = props(calc)
        files = {}

        def out(name):
            files[name] = os.path.join(work, "%s%d.%s" % (name, n, "csv" if "png" not in name else "png"))
            return files[name]
        lines = ["wait 1500", "drawn", "plist"]
        barriers = []
        for k, r in enumerate(rows or ()):
            b = "r%d_%d" % (n, k)
            barriers.append((b, "list " + r))
            lines += ["list " + r, "shot " + b, "rows " + r, "tablecopy " + r]
        rows = rows or ()
        if "MOs" in rows:
            lines += ["list MOs", "wait 1000", "mopick 1", "wait %d" % MO_WAIT, "mosurf"]
        if "Vibrational Frequencies" in rows:
            lines += ["list Vibrational Frequencies", "wait 1000", "spectrumcsv " + out("spectrum")]
        if rows and "IRCENERGY" in sig:
            lines += ["ircpath " + out("irc")]
        if rows and "SCANENERGY" in sig:
            lines += ["scancsv " + out("scan")]
        if rows and "PULLFORCE" in sig:
            lines += ["pullcsv " + out("pull")]
            if os.path.basename(calc) == "Dynamics":
                b = "u%d" % n
                barriers.append((b, "umbrella WHAM"))
                lines += ["umbrellapage", "wait 1000", "umbrellastate", "umbrellawham",
                          "shot " + b, "umbrellaexport " + out("pmf"), "umbrellastate"]
        if rows and GMXA_ON.search(calc) and "MD Analysis" in rows:
            lines += ["list MD Analysis", "gmxa wait", "gmxa state"]
            for kind in GMXA_KINDS:
                b = "g%d_%s" % (n, kind)
                barriers.append((b, "MD Analysis " + kind))
                lines += ["gmxa analysis " + kind, "gmxa run", "shot " + b,
                          "gmxa state", "gmxa dump " + out("gmxa-" + kind)]
        with open(org.script, "w") as h:
            h.write("\n".join(["shot open%d" % n] + lines + ["shot done%d" % n]) + "\n")
        m = org.mark()
        t0 = time.time()
        self.resync()
        org.send("start CalculationViewer file://" + calc)
        up = self.barrier("open%d" % n, 120)
        secs = time.time() - t0
        problems, notes, times = [], [], []
        if not up:
            problems.append("no Viewer tab within 120 s")
        elif secs > OPEN_LIMIT:
            problems.append("the Viewer took %.0f s to open" % secs)
        elif secs > WARN_LIMIT:
            notes.append("slow: the Viewer took %.1f s to open" % secs)
        last = time.time()
        for b, what in barriers if up else ():
            limit = 660 if what.startswith(("MD Analysis", "umbrella")) else 120
            ok = self.barrier(b, limit)
            now = time.time()
            times.append((what, now - last, ok))
            if not ok:
                problems.append("%s: did not finish within %d s" % (what, limit))
            elif what.startswith("list ") and now - last > ROW_LIMIT:
                problems.append("%s took %.0f s" % (what, now - last))
            elif now - last > WARN_LIMIT:
                notes.append("slow: %s took %.1f s" % (what, now - last))
            last = time.time()
            if not org.alive():
                break
        done = up and self.barrier("done%d" % n, 120 + 3 * len(lines))
        open(org.script, "w").close()
        if up and not done:
            problems.append("the script did not finish")
        text = org.logText(m)
        outs, info = org.scriptOut(m)
        listed = [i[len("BUILDER: entry "):].split("/", 1)[-1] for i in info
                  if i.startswith("BUILDER: entry ")]
        if done and not listed and sig:
            problems.append("the Properties list is empty")
        drawn = re.findall(r"BUILDER: drawn.* total=(\d+) of (-?\d+)", text)
        if up and (not drawn or int(drawn[-1][0]) <= 0 or int(drawn[-1][1]) <= 0):
            problems.append("no structure drawn (%s)" % (drawn[-1] if drawn else "no answer"))
        for o in outs:
            if ": ok" in o or o.startswith("shot ") or DUMP_MISS.match(o):
                continue
            gone = re.match(r"list (.*): not in the Properties list", o)
            if gone and gone.group(1) not in listed:
                continue
            if re.search(r"no (MOs|Vibrational Frequencies) panel", o) and \
                    not set(("MOs", "Vibrational Frequencies")) & set(listed):
                continue
            problems.append("script: " + o)
        for line in text.splitlines():
            if go.ERRORS.search(line) and not go.INFO.search(line) \
                    and "ECCE_BUILDER_SCRIPT" not in line \
                    and "ECCE_TEST_ORGANIZER" not in line:
                problems.append("log: " + line.strip()[:200])
        if "MOs" in rows and "MOs" in listed:
            st = [dict((l.split(" ", 1) + [""])[:2] for l in part.splitlines() if l)
                  for part in re.findall(r"^BUILDER: mosurf\n(.*?)^BUILDER: mosurf end",
                                         text, re.S | re.M)]
            if not st or int(st[-1].get("surface_nodes", "0") or 0) <= 0:
                problems.append("MOs: orbital 1 not drawn within %d s" % (MO_WAIT // 1000))
        for name, path in sorted(files.items()):
            size = os.path.getsize(path) if os.path.exists(path) else 0
            body = read(path) if size and not path.endswith(".png") else ""
            if not size or (body and len(body.splitlines()) < 2):
                problems.append("%s: nothing exported" % name)
        for l in re.findall(r"^BUILDER: (umbrella(?:state|wham) .*|gmxa analysis=.*)$", text, re.M):
            notes.append(l[:300])
        shown = []
        for l in info:
            if l.startswith("BUILDER: ") and not l.startswith(("BUILDER: entry ", "BUILDER: drawn")):
                shown += floats(l)
        for path in files.values():
            if not path.endswith(".png"):
                shown += floats(read(path))
        if self.keepDir:
            dump = os.path.join(self.keepDir, re.sub(r"[^\w.-]+", "_", label(calc)) + ".log")
            with open(dump, "w") as h:
                h.write(text)
            for name, path in files.items():
                if os.path.exists(path):
                    shutil.copy(path, dump[:-4] + "." + os.path.basename(path))
        if not org.alive():
            problems.append("the Organizer died: " + text[-800:].replace("\n", " | "))
            self.stop()
            return listed, problems, notes, shown, secs, times
        asked, tabs = self.closeViewer()
        if asked:
            problems.append("closing the Viewer asked a question")
        if rr.tabIndex(tabs, "Viewer") is not None:
            problems.append("the Viewer tab did not close: " + tabs)
            self.stop()
        return listed, problems, notes, shown, secs, times

    def calc(self, calc):
        sig = props(calc)
        problems = []
        if sig and sig not in self.known:
            listed, problems, _, _, _, _ = self.view(calc, None)
            if listed is None:
                return None
            self.known[sig] = listed
        listed, more, notes, shown, secs, times = self.view(calc, self.known.get(sig, []))
        problems += more
        extra = [r for r in listed or () if r not in self.known.get(sig, [])]
        if extra and sig:
            self.known[sig] = listed
            listed, more, notes, shown, secs, times = self.view(calc, listed)
            problems += more
        return listed, problems, notes, shown, secs, times


def label(calc):
    parts = calc.split(os.sep)
    return "/".join(parts[parts.index(PROJECT) + 1:]) if PROJECT in parts else calc


def checksFor(calc):
    app = meta(calc, "application")
    if app.startswith("Gaussian"):
        return g16Checks(calc)
    if app.startswith("ORCA"):
        return orcaChecks(calc)
    if app.startswith("GROMACS"):
        return gmxChecks(calc)
    return [], "no checks for %s" % app


def chosen(local):
    only = os.environ.get("ECCE_SPRINGLABS_ONLY")
    out = []
    for c, app, state in rr.calcsUnder(os.path.join(local, PROJECT)):
        if state in ("Ready", "Created", "Incomplete") or not os.path.isdir(os.path.join(c, "Outputs")):
            continue
        if only:
            if not re.search(only, c):
                continue
        elif MD_WINDOWS.search(c) and not MD_OPEN.search(c):
            continue
        out.append((c, app, state))
    return out


def run(display, root, data, src, keepDir):
    local = os.path.join(data, "users", "local")
    shutil.copytree(src, os.path.join(local, PROJECT), symlinks=True,
                    ignore=shutil.ignore_patterns(".ecce-meta.lock"))
    op = Opener(display, root, data, {"ECCE_NO_EXAMPLE_IMPORT": "1"})
    op.keepDir = keepDir
    calcs = chosen(local)
    print("opening %d calculations" % len(calcs), flush=True)
    try:
        for calc, app, state in calcs:
            name = label(calc)
            checks, source = checksFor(calc)
            got = op.calc(calc)
            if got is None:
                fail("%s: the Viewer did not open" % name)
                results.append((name, app, state, None, ["the Viewer did not open"], [], [], source))
                continue
            listed, problems, notes, shown, secs, times = got
            sp = spot(calc, checks, shown)
            for what, v, stored, seen, verdict in sp:
                if verdict.startswith("MISMATCH"):
                    problems.append("%s: output %r, stored %r: %s" % (what, v, stored, verdict))
            results.append((name, app, state, secs, problems, notes, sp,
                            source, listed, times))
            if problems:
                fail("%s" % name, "\n".join(problems[:15]))
            else:
                print("ok    %s (%s, %s): %.1f s, %d rows: %s" % (
                    name, app, state, secs, len(listed or ()), ", ".join(listed or ())), flush=True)
            for what, v, stored, seen, verdict in sp:
                print("      %-40s output=%s stored=%s %s" % (what, v, stored, verdict), flush=True)
            for n in notes:
                print("      note: " + n, flush=True)
    finally:
        op.stop()


def report(path):
    with open(path, "w") as h:
        for r in results:
            name, app, state, secs = r[:4]
            problems, notes, sp, source = r[4], r[5], r[6], r[7]
            listed = r[8] if len(r) > 8 else []
            times = r[9] if len(r) > 9 else []
            h.write("## %s (%s, %s)\n" % (name, app, state))
            h.write("open: %s s; output: %s\n" % ("-" if secs is None else "%.1f" % secs,
                                                 os.path.basename(source or "")))
            h.write("rows: %s\n" % ", ".join(listed or ()))
            if times:
                h.write("times: %s\n" % "; ".join("%s %.1f s%s" % (w[5:] if w.startswith("list ") else w,
                                                                    t, "" if ok else " (timeout)")
                                                   for w, t, ok in times))
            for what, v, stored, seen, verdict in sp:
                h.write("check: %s: output %s, stored %s: %s\n" % (what, v, stored, verdict))
            for p in problems:
                h.write("PROBLEM: %s\n" % p)
            for n in notes:
                h.write("note: %s\n" % n)
            h.write("\n")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--keep", action="store_true")
    parser.add_argument("--report", help="write the per-calculation results here")
    parser.add_argument("--dumps", help="keep each tab's log and exports in this folder")
    args, rest = parser.parse_known_args()
    src = os.environ.get("ECCE_SPRINGLABS_DIR", DEFAULT_SRC)
    if not os.path.isdir(src):
        print("SKIP: no spring lab project at %s (ECCE_SPRINGLABS_DIR)" % src)
        return SKIP
    if args.dumps:
        os.makedirs(args.dumps, exist_ok=True)

    def checkApp(display, name, res, verbose=False):
        import one_process_test as opt
        opt.setLayout(display, "normal")
        root = tempfile.mkdtemp(prefix="ecce-springlabs-")
        data = os.path.join(root, "data")
        os.makedirs(os.path.join(data, "users", "local"))
        print("work folder: %s, project %s" % (root, src), flush=True)
        try:
            run(display, root, data, src, args.dumps)
        except Exception as e:     # a runner error is a failure, not a pass
            traceback.print_exc()
            fail("runner error: %r" % e)
        finally:
            if args.report:
                report(args.report)
            if not args.keep:
                shutil.rmtree(root, ignore_errors=True)
        slow = sorted((r[3] or 0, r[0]) for r in results)[::-1][:5]
        print("slowest opens: " + "; ".join("%.1f s %s" % s for s in slow))
        print("%d calculations opened, %d with problems" % (len(results), len(failures)))
        if failures:
            res.fail("springlabs_open", "; ".join(failures[:30]))

    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer", "--budget", "9000"] + rest
    rc = run_tests.main()
    if rc == 0 and not results and not failures:
        print("FAIL  nothing was opened")
        return 1
    return rc


if __name__ == "__main__":
    sys.exit(main())
