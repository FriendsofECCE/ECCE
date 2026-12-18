#!/usr/bin/env python3
"""Checks the spring-course calculations in an ECCE project (#564).

    check_results.py [PROJECT] [--golden DIR]

PROJECT is a local-data project folder or a name under the local data folder
(default: springcourse).  For every calculation: its state, and for Complete ones
the key results read from the code's own output (final energy, imaginary
frequencies, NBO charges where requested, Raman activities, IRC points, MD
convergence).  Lines starting with '!' are things to look at.

Results are read from the output files, not from ECCE's parsed properties, so the
check does not share a parser with what it checks.  The Gaussian/ORCA counterpart
check is a local sanity check only (number of imaginaries, ordering of relative
energies); its output is not for publication.

With --golden (default data/client/examples/test/springcourse when it exists),
energies and imaginary counts are compared with the calculation of the same
relative path there.
"""
import argparse
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
DATA = os.path.join(os.environ.get("ECCE_LOCAL_DATA", os.path.expanduser("~/.ECCE-local")), "users", "local")
GOLDEN = os.path.join(REPO, "data", "client", "examples", "test", "springcourse")
HARTREE_KCAL = 627.5095
# Calculations that are transition states by construction: exactly one imaginary.
TS_NAMES = ("ts-freq", "ts-neb", "butadiene-scan-max-freq")


def meta(path):
    out = {}
    try:
        for l in open(os.path.join(path, ".ecce-meta"), errors="replace"):
            f = l.rstrip("\n").split("\t")
            if len(f) >= 4 and f[0] == ".":
                out[f[1].rsplit(":", 1)[-1].rsplit("/", 1)[-1]] = f[3]
    except OSError:
        pass
    return out


def calculations(root):
    for dirpath, dirs, files in os.walk(root):
        dirs[:] = sorted(d for d in dirs if d not in ("Inputs", "Outputs", "Parameters", "Props")
                         and not d.startswith("."))
        if ".ecce-meta" in files and meta(dirpath).get("state"):
            yield dirpath


def read(path):
    try:
        return open(path, errors="replace").read()
    except OSError:
        return ""


def base(name):
    return re.sub(r"_r\d+$", "", name)


# ---- Gaussian 16 ----------------------------------------------------------

def g16_route(calc):
    # Route lines wrap: read from the first '#' line to the next blank line.
    for f in glob.glob(os.path.join(calc, "Inputs", "*.g16in")) + glob.glob(os.path.join(calc, "Inputs", "*.com")):
        lines, on = [], False
        for l in read(f).splitlines():
            if l.startswith("#"):
                on = True
            if on:
                if not l.strip():
                    break
                lines.append(l.strip())
        return " ".join(lines)
    return ""


def g16(calc, out):
    t = read(out)
    route = g16_route(calc).lower()
    r = {"normal": "Normal termination of Gaussian" in t, "error": "Error termination" in t}
    e = re.findall(r"SCF Done:\s+E\(\S+\)\s+=\s+(-?\d+\.\d+)", t)
    r["energy"] = float(e[-1]) if e else None
    g = re.findall(r"Sum of electronic and thermal Free Energies=\s+(-?\d+\.\d+)", t)
    r["gibbs"] = float(g[-1]) if g else None
    if "freq" in route:
        fr = [float(x) for l in re.findall(r"Frequencies --\s+(.*)", t) for x in l.split()]
        r["freqs"] = fr
    if "opt" in route:
        r["opt_converged"] = "Stationary point found" in t
    if "nbo" in route:
        r["nbo"] = "Summary of Natural Population Analysis" in t
        r["nbo_wanted"] = True
    if "raman" in route:
        r["raman_wanted"] = True
        act = [float(x) for l in re.findall(r"Raman Activ --\s+(.*)", t) for x in l.split()]
        r["raman"] = len(act), sum(1 for a in act if a > 0)
    if "irc" in route:
        pts = set(re.findall(r"Point Number:\s+(\d+)\s+Path Number:\s+(\d+)", t))
        r["irc"] = (len(pts), "Reaction path calculation complete" in t)
    return r


# ---- ORCA -----------------------------------------------------------------

def orca(calc, out):
    t = read(out)
    inp = read(os.path.join(calc, "Inputs", "orca.orcain"))
    kw = " ".join(l for l in inp.splitlines() if l.lstrip().startswith("!")).lower().split()
    r = {"normal": "ORCA TERMINATED NORMALLY" in t, "error": "ORCA finished by error" in t}
    e = re.findall(r"FINAL SINGLE POINT ENERGY\s+(-?\d+\.\d+)", t)
    r["energy"] = float(e[-1]) if e else None
    g = re.findall(r"Final Gibbs free energy\s+\.\.\.\s+(-?\d+\.\d+)", t)
    r["gibbs"] = float(g[-1]) if g else None
    if any(k in kw for k in ("freq", "numfreq", "neb-ts")):
        i = t.rfind("VIBRATIONAL FREQUENCIES")
        blk = t[i:t.find("NORMAL MODES", i)] if i >= 0 else ""
        r["freqs"] = [float(x) for x in re.findall(r"^\s*\d+:\s+(-?\d+\.\d+) cm\*\*-1", blk, re.M)
                      if abs(float(x)) > 1e-6]
    if "opt" in kw:
        r["opt_converged"] = "THE OPTIMIZATION HAS CONVERGED" in t or "HURRAY" in t
    if "nbo" in kw:
        r["nbo_wanted"] = True
        r["nbo"] = "Summary of Natural Population Analysis" in t or "NATURAL POPULATIONS" in t
        r["nbo_skipped"] = "Skipping NBO-Analysis" in t
    if re.search(r"^\s*polar\s+1", inp, re.I | re.M) and "freq" in " ".join(kw):
        r["raman_wanted"] = True
        i = t.rfind("RAMAN SPECTRUM")
        act = []
        for l in (t[i:].splitlines()[1:] if i >= 0 else []):
            m = re.match(r"\s*\d+:\s+(-?\d+\.\d+)\s+(\d+\.\d+)", l)
            if m:
                act.append(float(m.group(2)))
            elif act:
                break
        r["raman"] = len(act), sum(1 for a in act if a > 0)
    if "irc" in kw:
        i = t.rfind("IRC PATH SUMMARY")
        steps = re.findall(r"^\s*\d+\s+-?\d+\.\d+\s+-?\d+\.\d+\s+\d+\.\d+\s+\d+\.\d+", t[i:], re.M) if i >= 0 else []
        r["irc"] = (len(steps), "<= TS" in t[i:] if i >= 0 else False)
    if "neb-ts" in kw:
        r["ts_converged"] = "HURRAY" in t
    return r


# ---- GROMACS --------------------------------------------------------------

def gromacs(calc, out):
    t = read(out)
    # Prepare runs pdb2gmx/solvate/genion, not mdrun: ECCE's own end line marks success.
    r = {"normal": "Finished mdrun" in t or "Final exit status = 0" in t, "error": "Fatal error" in t}
    m = re.findall(r"converged to Fmax < (\S+) in (\d+) steps", t)
    if m:
        r["em"] = m[-1]
    p = re.findall(r"Potential Energy\s+=\s+(-?[\d.e+-]+)", t)
    r["epot"] = float(p[-1]) if p else None
    gro = glob.glob(os.path.join(calc, "Outputs", "*.gro"))
    if gro:
        lines = read(sorted(gro)[0]).splitlines()
        if len(lines) > 2:
            r["atoms"] = lines[1].strip()
            r["box"] = lines[-1].strip()
    return r


def analyse(calc):
    o = os.path.join(calc, "Outputs")
    for pat, fn, code in (("*.g16out", g16, "g16"), ("*.orcaout", orca, "orca"), ("*.gmxlog", gromacs, "gromacs")):
        f = sorted(glob.glob(os.path.join(o, pat)))
        if f:
            return code, fn(calc, f[0])
    if glob.glob(os.path.join(calc, "Inputs", "*.g16in")):
        return "g16", None
    if glob.glob(os.path.join(calc, "Inputs", "*.orcain")):
        return "orca", None
    return "?", None


def describe(name, code, r):
    """One-line summary and a list of flags for a Complete calculation."""
    parts, flags = [], []
    if r is None:
        return "no output file", ["Complete but no output file in Outputs/"]
    if not r.get("normal"):
        flags.append("no normal termination in the output")
    if r.get("error"):
        flags.append("error termination in the output")
    if r.get("energy") is not None:
        parts.append("E=%.6f" % r["energy"])
    if r.get("gibbs") is not None:
        parts.append("G=%.6f" % r["gibbs"])
    if "opt_converged" in r:
        parts.append("opt " + ("converged" if r["opt_converged"] else "NOT converged"))
        if not r["opt_converged"]:
            flags.append("optimisation not converged")
    if "ts_converged" in r and not r["ts_converged"]:
        flags.append("NEB-TS did not converge")
    if "freqs" in r:
        fr = r["freqs"]
        imag = [f for f in fr if f < 0]
        parts.append("%d freqs, %d imag%s" % (len(fr), len(imag),
                                              " (%s)" % ", ".join("%.0f" % f for f in imag) if imag else ""))
        r["nimag"] = len(imag)
        want = 1 if base(name) in TS_NAMES else 0
        if not fr:
            flags.append("frequencies requested but none found")
        elif len(imag) != want:
            flags.append("%d imaginary frequencies, expected %d" % (len(imag), want))
        elif want == 0 and min(fr) < 20:
            flags.append("lowest frequency %.1f cm-1 (soft mode)" % min(fr))
    if r.get("nbo_wanted"):
        parts.append("NBO " + ("present" if r.get("nbo") else "MISSING"))
        if not r.get("nbo"):
            flags.append("NBO requested but no natural charges" +
                         (" (ORCA: NBOEXE not set on the machine, NBO skipped)" if r.get("nbo_skipped") else ""))
    if r.get("raman_wanted"):
        n, pos = r.get("raman", (0, 0))
        parts.append("Raman %d modes (%d >0)" % (n, pos))
        if n == 0 or pos == 0:
            flags.append("Raman activities requested but none found")
    if "irc" in r:
        n, done = r["irc"]
        parts.append("IRC %d points%s" % (n, "" if done else " (no completion/TS marker)"))
        if n < 3 or not done:
            flags.append("IRC incomplete")
    if code == "gromacs":
        if "em" in r:
            parts.append("EM Fmax<%s in %s steps" % r["em"])
        if r.get("epot") is not None:
            parts.append("Epot=%.4g kJ/mol" % r["epot"])
        if "atoms" in r:
            parts.append("%s atoms, box %s" % (r["atoms"], r["box"]))
    return ", ".join(parts), flags


def counterpart_checks(results):
    """Gaussian vs ORCA, same exercise and calculation name: local sanity only."""
    newest = {}
    for rel, (state, code, r) in sorted(results.items()):
        if state != "Complete" or not r or code not in ("g16", "orca"):
            continue
        parts = rel.split(os.sep)
        if len(parts) < 3:
            continue
        key = (parts[0], code, base(parts[-1]))
        newest[key] = r      # sorted order: _r2 after the original, _r3 after _r2
    out = []
    names = sorted({(ex, n) for ex, _, n in newest})
    for ex, n in names:
        a, b = newest.get((ex, "g16", n)), newest.get((ex, "orca", n))
        if a and b and "nimag" in a and "nimag" in b and a["nimag"] != b["nimag"]:
            out.append("%s/%s: imaginary count differs between the two codes (%d vs %d)"
                       % (ex, n, a["nimag"], b["nimag"]))

    def rel_energy(ex, code, combo):
        tot = 0.0
        for n, c in combo:
            r = newest.get((ex, code, n))
            if not r or r.get("energy") is None:
                return None
            tot += c * r["energy"]
        return tot * HARTREE_KCAL

    da = "exercise1-diels-alder"
    checks = [
        (da, "reaction energy (product - complex)", [("cyclohexene-product", 1), ("reactant-complex", -1)], "<0"),
        (da, "s-cis - s-trans", [("butadiene-s-cis", 1), ("butadiene-s-trans", -1)], ">0"),
        (da, "rotation barrier (scan max - s-trans)", [("butadiene-scan-max-freq", 1), ("butadiene-s-trans", -1)], ">0"),
        ("exercise2-hydrogen-bond", "binding (complex - phenol - water)",
         [("phenol-water-complex", 1), ("phenol", -1), ("water", -1)], "<0"),
    ]
    for code, ts in (("g16", "ts-freq"), ("orca", "ts-neb")):
        checks.append((da, "barrier (%s - complex, %s)" % (ts, code), [(ts, 1), ("reactant-complex", -1)], ">0", code))
    for c in checks:
        ex, label, combo, sign = c[:4]
        codes = (c[4],) if len(c) > 4 else ("g16", "orca")
        vals = {code: rel_energy(ex, code, combo) for code in codes}
        shown = ", ".join("%s %s" % (code, "%.1f kcal/mol" % v if v is not None else "n/a") for code, v in vals.items())
        bad = [code for code, v in vals.items() if v is not None and ((v >= 0) if sign == "<0" else (v <= 0))]
        out.append("%s%s: %s%s" % ("! " if bad else "  ", label, shown,
                                     "  (expected %s for %s)" % (sign, ", ".join(bad)) if bad else ""))
    return out


def golden_checks(results, golden):
    out = []
    for rel, (state, code, r) in sorted(results.items()):
        g = os.path.join(golden, rel)
        if state != "Complete" or not r or not os.path.isdir(g):
            continue
        gcode, gr = analyse(g)
        if not gr:
            continue
        describe(os.path.basename(rel), gcode, gr)     # fills nimag
        if r.get("energy") is not None and gr.get("energy") is not None and abs(r["energy"] - gr["energy"]) > 1e-5:
            out.append("! %s: energy %.6f, golden %.6f" % (rel, r["energy"], gr["energy"]))
        if "nimag" in r and "nimag" in gr and r["nimag"] != gr["nimag"]:
            out.append("! %s: %d imaginary, golden %d" % (rel, r["nimag"], gr["nimag"]))
        if not out or not out[-1].startswith("! " + rel):
            out.append("  %s: matches golden" % rel)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("project", nargs="?", default="springcourse")
    ap.add_argument("--golden", default=GOLDEN)
    a = ap.parse_args()
    root = a.project if os.path.isabs(a.project) else os.path.join(DATA, a.project)
    if not os.path.isdir(root):
        sys.exit("check_results: no project %s" % root)

    results, flagged, states = {}, 0, {}
    calcs = list(calculations(root))
    names = {os.path.relpath(c, root) for c in calcs}
    for c in calcs:
        rel = os.path.relpath(c, root)
        m = meta(c)
        state = m.get("state", "?")
        states[state] = states.get(state, 0) + 1
        code, r = analyse(c) if state == "Complete" else (analyse(c)[0], None)
        results[rel] = (state, code, r)
        flags = []
        if state == "Complete":
            summary, flags = describe(os.path.basename(c), code, r)
        else:
            summary = m.get("job_jobid") and "job %s" % m["job_jobid"] or ""
            rerun = [n for n in names if base(n) == rel and n != rel]
            if state in ("Unsuccessful", "Failed", "Killed"):
                ok = [n for n in rerun if meta(os.path.join(root, n)).get("state") == "Complete"]
                if ok:
                    summary = "superseded by %s" % ", ".join(sorted(ok))
                else:
                    flags.append("%s with no Complete rerun" % state)
        flagged += bool(flags)
        print("%-58s %-8s %-12s %s" % (rel, code, state, summary))
        for f in flags:
            print("    ! " + f)

    print("\nStates: " + ", ".join("%s %d" % kv for kv in sorted(states.items())))
    print("Calculations with flags: %d" % flagged)
    print("\nGaussian/ORCA sanity (local check only, not for publication):")
    for l in counterpart_checks(results):
        print("  " + l)
    print("\nGoldens:")
    if os.path.isdir(a.golden):
        for l in golden_checks(results, a.golden) or ["  no calculation in common with %s" % a.golden]:
            print("  " + l)
    else:
        print("  none (%s does not exist)" % a.golden)


if __name__ == "__main__":
    main()
