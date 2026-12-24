#!/usr/bin/env python3
"""ecce-umbrella (#762): umbrella sampling from a GROMACS pull run, and WHAM.

Wx-free; works on stored GROMACS calculations (or plain run directories) and
talks to no ECCE session.  The Builder's Umbrella Sampling panel draws what
this prints with --json.

  ecce-umbrella windows <pull calc> [--spacing 0.1] [--from D] [--to D]
                     frames of the pull trajectory at the chosen spacing of
                     the pull coordinate (frame, time, distance)
  ecce-umbrella extract <pull calc> --out DIR [same choices]
                     writes window_NN.gro (the whole system, box included)
  ecce-umbrella pack --out gromacs.gmxwin --archive window_starts.gmxtgz
                     [--eq A.mdp] --prod B.mdp N:DISTANCE:FILE.gro ...
                     all windows as the input of one job (#1506)
  ecce-umbrella wham <window calc>... [--bins 200] [--temp 300]
                     [--begin PS] [--zero end|min|none] [--jacobian]
                     gmx wham on the windows' topol.tpr and pullf.xvg: the PMF
                     (kJ/mol) and the histograms, with overlap warnings;
                     per window the mean distance, its spread and how far
                     the mean moves from the first half to the second.
                     --begin leaves out the first PS ps of each window,
                     counted from that window's own start

A calculation's files are looked for in its Outputs folder, then in the folder
itself.  The pull coordinate comes from pullx.xvg/pullf.xvg, else from the
stored properties PULLTIME, PULLDIST and PULLFORCE.

windows and extract read the trajectory with ECCE's own mdanalysis, and the names
of the atoms from ecce_pp.top; gmx is asked only for a run without that file, and
by wham.  gmx is --gmx, else $ECCE_GROMACS, else gmx or gmx_mpi on PATH.
"""
import argparse
import csv
import gzip
import importlib.machinery
import importlib.util
import io
import json
import math
import os
import re
import shutil
import sys
import tarfile
import tempfile
import zlib
import xml.etree.ElementTree as ET

_here = os.path.dirname(os.path.abspath(__file__))


def _load(module, installed):
    sys.path.insert(0, _here)
    try:
        return __import__(module)
    except ImportError:
        l = importlib.machinery.SourceFileLoader(module, os.path.join(_here, installed))
        s = importlib.util.spec_from_loader(module, l)
        m = importlib.util.module_from_spec(s)
        l.exec_module(m)
        return m
    finally:
        sys.path.pop(0)


GA = _load("ecce_gmxanalysis", "ecce-gmxanalysis")
Failure = GA.Failure

R_KJ = 8.314462618e-3
# Neighbouring windows whose normalised histograms share less than this are
# reported: the WHAM profile across such a gap is not trustworthy.
MIN_OVERLAP = 0.05
# summed window counts below this fraction of the fullest bin: no support
SUPPORT_FRACTION = 0.01


# --- pull data ---------------------------------------------------------------

def _prop_vector(calc, name):
    try:
        t = ET.parse(os.path.join(calc, "Props", name)).getroot().text
    except (OSError, ET.ParseError):
        return None
    return [float(v) for v in t.split()] if t else None


def pull_series(calc):
    """-> (times ps, coordinate nm, force kJ/mol/nm or None)."""
    px = GA.find_file(calc, "pullx.xvg")
    if px:
        c = GA.read_xvg(px)[0]
        pf = GA.find_file(calc, "pullf.xvg")
        f = GA.read_xvg(pf)[0][1] if pf else None
        return c[0], c[1], f
    t, x = _prop_vector(calc, "PULLTIME"), _prop_vector(calc, "PULLDIST")
    if not t or not x:
        raise Failure("%s has no pull data (pullx.xvg or the PULLDIST property): "
                      "is it a pulling run?" % calc)
    return t, x, _prop_vector(calc, "PULLFORCE")


def interp(ts, xs, t):
    if t <= ts[0]:
        return xs[0]
    if t >= ts[-1]:
        return xs[-1]
    lo, hi = 0, len(ts) - 1
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if ts[mid] <= t:
            lo = mid
        else:
            hi = mid
    w = (t - ts[lo]) / (ts[hi] - ts[lo]) if ts[hi] > ts[lo] else 0.0
    return xs[lo] + w * (xs[hi] - xs[lo])


def trajectory(calc):
    for n in ("traj.xtc", "traj.trr"):
        p = GA.find_file(calc, n)
        if p:
            return p
    if GA.find_file(calc, "pullx.xvg"):
        raise Failure(GA.why_missing(calc, "traj.xtc"))
    raise Failure("%s has no trajectory (traj.xtc): tick Write trajectory "
                  "in the pull run's settings" % calc)


def frame_times(calc):
    """The trajectory of the run and the times of its frames that have positions."""
    path = trajectory(calc)
    rows = GA.run_mdanalysis(GA.Gmx(None, None, 1), ["--frames", "--traj", path])
    return path, [float(w[2]) for w in rows if w[0] == "frame"]


def pick_windows(times, dists, spacing, lo=None, hi=None):
    """One frame per target lo, lo+spacing, ...: the frame nearest each target.

    Targets the pull never reached are left out; a frame serves one target.
    """
    if spacing <= 0:
        raise Failure("the spacing must be positive")
    dmin, dmax = min(dists), max(dists)
    lo = dmin if lo is None else max(lo, dmin)
    hi = dmax if hi is None else min(hi, dmax)
    picks, used = [], set()
    target = lo
    while target <= hi + 1e-9:
        best = min(range(len(dists)), key=lambda i: abs(dists[i] - target))
        if best not in used and abs(dists[best] - target) <= spacing / 2:
            used.add(best)
            picks.append({"frame": best, "time": times[best],
                          "distance": dists[best], "target": target})
        target += spacing
    return picks


def do_windows(a, gmx=None):
    calc = GA.calc_dir(a.calc)
    t, x, _ = pull_series(calc)
    xtc, ft = frame_times(calc)
    fd = [interp(t, x, v) for v in ft]
    picks = pick_windows(ft, fd, a.spacing, a.lo, a.hi)
    return {"analysis": "windows", "calc": calc, "trajectory": xtc,
            "frames": len(ft), "spacing": a.spacing, "windows": picks,
            "pull": {"time": t, "distance": x}}


def do_extract(a, gmx=None):
    res = do_windows(a)
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    g = GA.Gmx(a.gmx, out, 1)
    atoms = GA.topology(res["calc"], g)
    names = os.path.join(out, "ecce_names.txt")
    picks = []
    try:
        with open(names, "w") as h:
            for at, (_, _, number) in zip(atoms, GA.places(atoms)):
                h.write("%d %s %s\n" % (number, at[1], at[2]))
        for i, w in enumerate(res["windows"]):
            name = "window_%02d.gro" % (i + 1)
            picks.append("%d:%s" % (w["frame"], name))
            w["file"] = os.path.join(out, name)
        if picks:
            GA.run_mdanalysis(g, ["--gro", "ecce_names.txt", "--traj", res["trajectory"]] + picks)
    finally:
        if os.path.exists(names):
            os.remove(names)
    res["analysis"] = "extract"
    return res


# --- WHAM ----------------------------------------------------------------------

DISTANCE = "@ECCE_WINDOW_DISTANCE@"
_FLIP = bytes(int(format(b, "08b")[::-1], 2) for b in range(256))


def cksum(data):
    """The number the POSIX cksum command prints, which every job machine has."""
    n, length = len(data), b""
    while n:
        length += bytes((n & 255,))
        n >>= 8
    crc = zlib.crc32((data + length).translate(_FLIP), 0xffffffff)
    return int(format(crc, "032b")[::-1], 2)


def window_mdp(path, target):
    """The .mdp with the window's distance left open; nothing else is touched."""
    with open(path, encoding="utf-8", errors="surrogateescape") as f:
        text = f.read()
    out, n = [], 0
    for line in text.splitlines():
        if line.startswith("%"):
            raise Failure("a GROMACS setting may not begin with %: " + line)
        m = re.match(r"(\s*pull[-_]coord1[-_]init\s*=\s*)" + re.escape(target) + r"\s*$", line, re.I)
        if m:
            line, n = m.group(1) + DISTANCE, n + 1
        out.append(line)
    if n != 1:
        raise Failure("the windows would not differ: the pull run's extra lines set pull-coord1-init")
    return "\n".join(out) + "\n"


def do_pack(a, gmx):
    """All windows as two input files of one calculation: the text the job
    script reads and an archive with their starting structures."""
    rows = []
    with open(a.archive, "wb") as raw, \
            gzip.GzipFile("", "wb", 6, raw, mtime=0) as z, \
            tarfile.open(fileobj=z, mode="w", format=tarfile.USTAR_FORMAT) as tar:
        for w in a.window:
            number, target, path = w.split(":", 2)
            with open(path, "rb") as f:
                data = f.read()
            member = "window_%02d.gro" % int(number)
            info = tarfile.TarInfo(member)
            info.size = len(data)
            tar.addfile(info, io.BytesIO(data))
            rows.append("%%window %d %s %s %d %d" % (int(number), target, member, cksum(data), len(data)))
    first = a.window[0].split(":", 2)[1]
    # A line without "=" is an error for grompp, so an older ECCE, which takes
    # this for one run's .mdp, stops there.
    text = ["%windows 1", "%archive " + os.path.basename(a.archive)] + rows
    if a.eq:
        text += ["%section equilibration", window_mdp(a.eq, first).rstrip("\n")]
    text += ["%section production", window_mdp(a.prod, first).rstrip("\n")]
    with open(a.out, "w", encoding="utf-8", errors="surrogateescape", newline="\n") as f:
        f.write("\n".join(text) + "\n")
    return {"windows": len(rows), "archive_bytes": os.path.getsize(a.archive)}


def _write_pullf(calc, path):
    """pullf.xvg from the stored PULLTIME/PULLFORCE, when the file was not kept."""
    t, f = _prop_vector(calc, "PULLTIME"), _prop_vector(calc, "PULLFORCE")
    if not t or not f or len(t) != len(f):
        return False
    with open(path, "w") as h:
        h.write('@    title "Pull force"\n@    xaxis  label "Time (ps)"\n'
                '@    yaxis  label "Force (kJ/mol/nm)"\n@TYPE xy\n@ s0 legend "1"\n')
        for a, b in zip(t, f):
            h.write("%.4f\t%.6g\n" % (a, b))
    return True


def _from_own_start(src, path, begin, name):
    """Copy a pullf.xvg with its times counted from its first row.

    gmx wham -b is one time for all windows, on the clock in the files, and a
    window that continues another run starts at that run's end."""
    t0 = last = None
    kept = 0
    with open(src, errors="replace") as f, open(path, "w") as h:
        for line in f:
            if line.startswith(("@", "#")) or not line.strip():
                h.write(line)
                continue
            v = line.split(None, 1)
            t = float(v[0])
            if t0 is None:
                t0 = t
            last = t - t0
            kept += last >= begin - 1e-6
            h.write("%.4f\t%s" % (last, v[1] if len(v) > 1 else "\n"))
    if t0 is None:
        raise Failure("the pull force of %s is empty" % name)
    if kept < 2:
        raise Failure("nothing is left of the window %s: it is %g ps long, and the "
                      "first %g ps are to be left out" % (name, last, begin))


def window_drift(calc, begin):
    """Mean distance, spread (standard deviation) and the shift of the mean
    from the first half to the second, after `begin` ps; None without data."""
    try:
        t, x, _ = pull_series(calc)
    except Failure:
        return None
    if not t:
        return None
    pts = [(a - t[0], b) for a, b in zip(t, x) if a - t[0] >= begin - 1e-6]
    if len(pts) < 4:
        return None
    mid = 0.5 * (pts[0][0] + pts[-1][0])
    one = [b for a, b in pts if a < mid]
    two = [b for a, b in pts if a >= mid]
    if not one or not two:
        return None
    mean = sum(b for _, b in pts) / len(pts)
    spread = math.sqrt(sum((b - mean) ** 2 for _, b in pts) / len(pts))
    shift = sum(two) / len(two) - sum(one) / len(one)
    return {"mean": mean, "spread": spread, "shift": shift, "time": pts[-1][0] - pts[0][0],
            "moving": abs(shift) > spread}


def moving_sentence(drift):
    at = ["%.2f" % d["mean"] for d in sorted((d for d in drift if d and d["moving"]),
                                             key=lambda d: d["mean"])]
    if not at:
        return ""
    if len(at) == 1:
        return ("Window at %s nm is still moving: run it longer or leave out its beginning"
                % at[0])
    return ("Windows at %s and %s nm are still moving: run them longer or leave out their "
            "beginning" % (", ".join(at[:-1]), at[-1]))


def overlaps(hx, hists):
    """Normalised overlap of each window's histogram with the next one's (by mean)."""
    def mean(h):
        s = sum(h)
        return sum(x * v for x, v in zip(hx, h)) / s if s > 0 else 0.0
    order = sorted(range(len(hists)), key=lambda i: mean(hists[i]))
    out = []
    for i, j in zip(order, order[1:]):
        si, sj = sum(hists[i]) or 1.0, sum(hists[j]) or 1.0
        ov = sum(min(a / si, b / sj) for a, b in zip(hists[i], hists[j]))
        out.append({"from": i + 1, "to": j + 1, "at": 0.5 * (mean(hists[i]) + mean(hists[j])),
                    "overlap": ov})
    return out


def minima_and_barriers(x, y):
    """Local minima and maxima of the PMF, smoothed over 5 bins against noise."""
    n = len(y)
    s = [sum(y[max(0, i - 2):i + 3]) / len(y[max(0, i - 2):i + 3]) for i in range(n)]
    mins, maxs = [], []
    # the contact minimum of an ion pair can sit next to the first bin
    for i in range(1, n - 1):
        left, right = s[max(0, i - 3):i], s[i + 1:i + 4]
        if s[i] < min(left) and s[i] <= min(right):
            mins.append({"distance": x[i], "pmf": y[i], "kind": "minimum"})
        if s[i] > max(left) and s[i] >= max(right):
            maxs.append({"distance": x[i], "pmf": y[i], "kind": "maximum"})
    return mins, maxs


def significant(x, y, extrema, noise):
    """Mark the extrema that stand out from the noise.

    Neighbouring minimum/maximum pairs closer than `noise` in height are
    removed, smallest difference first (persistence), so a wiggle on a slope
    or a plateau never shows up as a barrier. The profile's two ends take
    part as boundaries but are not reported."""
    ext = sorted(extrema, key=lambda e: e["distance"])
    # merge same-kind runs (smoothing can leave two maxima without a minimum)
    seq = []
    for e in ext:
        if seq and seq[-1]["kind"] == e["kind"]:
            lower = e["pmf"] < seq[-1]["pmf"]
            if lower == (e["kind"] == "minimum"):
                seq[-1] = e
            continue
        seq.append(e)
    if not seq:
        return []
    other = {"minimum": "maximum", "maximum": "minimum"}
    seq = ([{"distance": x[0], "pmf": y[0], "kind": other[seq[0]["kind"]], "end": True}] + seq +
           [{"distance": x[-1], "pmf": y[-1], "kind": other[seq[-1]["kind"]], "end": True}])

    def more_extreme(a, b):
        if a["kind"] == "minimum":
            return a if a["pmf"] <= b["pmf"] else b
        return a if a["pmf"] >= b["pmf"] else b

    while len(seq) > 2:
        k = min(range(len(seq) - 1), key=lambda i: abs(seq[i]["pmf"] - seq[i + 1]["pmf"]))
        if abs(seq[k]["pmf"] - seq[k + 1]["pmf"]) >= noise:
            break
        a, b = seq[k], seq[k + 1]
        if not a.get("end") and not b.get("end"):
            del seq[k:k + 2]
        else:
            del seq[k + 1 if a.get("end") else k]
        # an end next to an extremum of its own kind: keep the more extreme one
        j = 0
        while j < len(seq) - 1:
            if seq[j]["kind"] == seq[j + 1]["kind"]:
                keep = more_extreme(seq[j], seq[j + 1])
                seq[j:j + 2] = [keep]
            else:
                j += 1
    return [e for e in seq if not e.get("end")]


def supported_range(px, hx, counts, fraction=SUPPORT_FRACTION):
    """First and last PMF index with histogram support: the summed counts of
    all windows at least `fraction` of their largest bin. Outside it gmx wham
    extrapolates, which gives the spike at the ends."""
    if not hx or not counts:
        return 0, len(px) - 1
    total = [sum(c[i] for c in counts if i < len(c)) for i in range(len(hx))]
    top = max(total) if total else 0.0
    if top <= 0:
        return 0, len(px) - 1

    def ok(r):
        k = min(range(len(hx)), key=lambda i: abs(hx[i] - r))
        return total[k] >= fraction * top
    good = [i for i, r in enumerate(px) if ok(r)]
    if len(good) < 2:
        return 0, len(px) - 1
    return good[0], good[-1]


def summarise(x, y, noise):
    """Global minimum, significant extrema and barriers above the deepest
    minimum, over the supported part of the profile."""
    pts = [(r, v) for r, v in zip(x, y) if math.isfinite(v)]
    if not pts:
        return {"all": [], "minima": [], "maxima": [], "global_minimum": None,
                "barriers": [], "depth": None}
    fx, fy = [p[0] for p in pts], [p[1] for p in pts]
    mins, maxs = minima_and_barriers(fx, fy)
    sig = significant(fx, fy, mins + maxs, noise)
    g = min(range(len(fy)), key=lambda i: fy[i])
    gmin = {"distance": fx[g], "pmf": fy[g], "kind": "minimum"}
    keys = {(e["distance"], e["kind"]) for e in sig}
    allx = sorted(mins + maxs, key=lambda e: e["distance"])
    for e in allx:
        e["significant"] = (e["distance"], e["kind"]) in keys
    smins = [e for e in sig if e["kind"] == "minimum"]
    # the deepest point is always listed, even at the edge of the support
    if not any(abs(e["pmf"] - gmin["pmf"]) < 1e-9 for e in smins):
        smins = sorted(smins + [gmin], key=lambda e: e["distance"])
    smaxs = [e for e in sig if e["kind"] == "maximum"]
    barriers = [{"distance": e["distance"], "pmf": e["pmf"], "height": e["pmf"] - gmin["pmf"]}
                for e in smaxs]
    return {"all": allx, "minima": smins, "maxima": smaxs, "global_minimum": gmin,
            "barriers": barriers, "depth": max(fy) - min(fy)}


def do_wham(a, gmx):
    calcs = [GA.calc_dir(c) for c in a.calcs]
    if len(calcs) < 2:
        raise Failure("WHAM needs at least two windows")
    if not (math.isfinite(a.begin) and a.begin >= 0):
        raise Failure("the time to leave out must be 0 ps or more")
    work = tempfile.mkdtemp(prefix="ecce-wham-")
    try:
        tprs, pfs = [], []
        for i, c in enumerate(calcs):
            tpr = GA.find_file(c, "topol.tpr")
            if not tpr:
                raise Failure("%s has no topol.tpr: has the window run?" % c)
            pf = GA.find_file(c, "pullf.xvg")
            if not pf:
                pf = os.path.join(work, "pullf_%03d.xvg" % i)
                if not _write_pullf(c, pf):
                    raise Failure("%s has no pull force (pullf.xvg or PULLFORCE)" % c)
            if a.begin > 0:
                own = os.path.join(work, "from_start_%03d.xvg" % i)
                _from_own_start(pf, own, a.begin, os.path.basename(c.rstrip("/")))
                pf = own
            tprs.append(tpr)
            pfs.append(pf)
        with open(os.path.join(work, "tpr.dat"), "w") as h:
            h.write("\n".join(tprs) + "\n")
        with open(os.path.join(work, "pullf.dat"), "w") as h:
            h.write("\n".join(pfs) + "\n")
        args = ["wham", "-it", "tpr.dat", "-if", "pullf.dat", "-o", "profile.xvg",
                "-hist", "histo.xvg", "-unit", "kJ", "-bins", str(a.bins),
                "-temp", "%g" % a.temp]
        # gmx wham skips the first 50 ps unless told otherwise
        args += ["-b", "%.10g" % a.begin]
        g = GA.Gmx(gmx, work, a.threads)
        g.run(args)
        prof = GA.read_xvg(os.path.join(work, "profile.xvg"))[0]
        hist = GA.read_xvg(os.path.join(work, "histo.xvg"))[0]
    finally:
        shutil.rmtree(work, ignore_errors=True)
    x, y = prof[0], prof[1]
    lo, hi = supported_range(x, hist[0], hist[1:], a.support)
    if a.jacobian:
        # distance geometry: remove the 4 pi r^2 volume term, W(r) = A(r) + 2RT ln r
        y = [v + 2 * R_KJ * a.temp * math.log(r) if r > 0 else v for r, v in zip(x, y)]
    tx, ty = x[lo:hi + 1], y[lo:hi + 1]
    finite = [v for v in ty if math.isfinite(v)]
    z = 0.0
    if a.zero == "end" and finite:
        ref = [v for v in ty[-max(1, len(ty) // 20):] if math.isfinite(v)]
        z = sum(ref) / len(ref) if ref else 0.0
    elif a.zero == "min" and finite:
        z = min(finite)
    y = [v - z for v in y]
    tx, ty = x[lo:hi + 1], y[lo:hi + 1]
    noise = a.noise if a.noise > 0 else R_KJ * a.temp
    summ = summarise(tx, ty, noise)
    ov = overlaps(hist[0], hist[1:])
    warnings = ["windows %d and %d barely overlap near %.3f nm (%.0f %%): add a window there"
                % (o["from"], o["to"], o["at"], 100 * o["overlap"])
                for o in ov if o["overlap"] < MIN_OVERLAP]
    drift = [window_drift(c, a.begin) for c in calcs]
    return {"analysis": "wham", "windows": calcs, "temperature": a.temp,
            "begin": a.begin, "drift": drift, "moving": moving_sentence(drift),
            "jacobian": a.jacobian, "zero": a.zero, "noise": noise,
            "pmf": {"distance": tx, "pmf": ty, "unit": "kJ/mol"},
            "pmf_full": {"distance": x, "pmf": y},
            "supported": {"from": x[lo], "to": x[hi]},
            "histograms": {"distance": hist[0], "counts": hist[1:]},
            "overlap": ov, "extrema": summ["all"], "minima": summ["minima"],
            "maxima": summ["maxima"], "global_minimum": summ["global_minimum"],
            "barriers": summ["barriers"], "depth": summ["depth"],
            "warnings": warnings, "commands": [" ".join(c) for c in g.commands]}


# --- reports -------------------------------------------------------------------

def text_report(res):
    out = io.StringIO()
    if res["analysis"] in ("windows", "extract"):
        out.write("%d windows from %d frames, spacing %g nm\n"
                  % (len(res["windows"]), res["frames"], res["spacing"]))
        out.write("%6s %8s %10s %10s\n" % ("window", "frame", "time/ps", "dist/nm"))
        for i, w in enumerate(res["windows"]):
            out.write("%6d %8d %10.2f %10.4f%s\n" % (i + 1, w["frame"], w["time"],
                      w["distance"], ("  " + w["file"]) if "file" in w else ""))
    else:
        out.write("PMF from %d windows at %g K%s\n" % (len(res["windows"]), res["temperature"],
                  ", with the 2RT ln r term" if res["jacobian"] else ""))
        out.write("supported %.3f to %.3f nm; extrema that differ from their neighbour "
                  "by more than %.2f kJ/mol\n" % (res["supported"]["from"],
                                                  res["supported"]["to"], res["noise"]))
        g = res["global_minimum"]
        for m in res["minima"]:
            out.write("minimum  %.3f nm  %8.2f kJ/mol%s\n" % (m["distance"], m["pmf"],
                      "  (deepest)" if g and m["distance"] == g["distance"] else ""))
        for m in res["barriers"]:
            out.write("maximum  %.3f nm  %8.2f kJ/mol  barrier %.2f kJ/mol above the deepest "
                      "minimum\n" % (m["distance"], m["pmf"], m["height"]))
        if res["depth"] is not None:
            out.write("highest - lowest: %.2f kJ/mol\n" % res["depth"])
        if res["begin"] > 0:
            out.write("the first %g ps of each window are left out\n" % res["begin"])
        out.write("%6s %9s %9s %9s  %s\n" % ("window", "mean/nm", "spread/nm", "shift/nm",
                                             "(shift of the mean, first half to second)"))
        for i, d in enumerate(res["drift"]):
            out.write("%6d %9.3f %9.3f %+9.3f%s\n" % (i + 1, d["mean"], d["spread"], d["shift"],
                      "  still moving" if d["moving"] else "") if d else
                      "%6d  no distances stored\n" % (i + 1))
        if res["moving"]:
            out.write(res["moving"] + "\n")
        for w in res["warnings"]:
            out.write("warning: %s\n" % w)
    return out.getvalue()


def csv_report(res):
    out = io.StringIO()
    w = csv.writer(out)
    if res["analysis"] == "wham":
        # the full profile and every extremum; the panel shows the supported part
        n = len(res["histograms"]["counts"])
        w.writerow(["distance_nm", "pmf_kJ_per_mol", "supported", "extremum", "significant"] +
                   ["hist_%d" % (i + 1) for i in range(n)] +
                   ["window", "left_out_ps", "mean_nm", "spread_nm", "shift_nm", "still_moving"])
        hx = res["histograms"]["distance"]
        ext = {e["distance"]: e for e in res["extrema"]}
        lo, hi = res["supported"]["from"], res["supported"]["to"]
        # one table: the windows' own columns stand beside the first rows
        px, py = res["pmf_full"]["distance"], res["pmf_full"]["pmf"]
        for i in range(max(len(px), len(res["drift"]))):
            if i < len(px):
                e = ext.get(px[i])
                row = [px[i], py[i], int(lo <= px[i] <= hi), e["kind"] if e else "",
                       (int(e["significant"]) if e else "")]
            else:
                row = [""] * 5
            row += [c[i] if i < len(hx) else "" for c in res["histograms"]["counts"]]
            if i < len(res["drift"]):
                d = res["drift"][i]
                row += [i + 1, res["begin"]] + ([d["mean"], d["spread"], d["shift"],
                                                 int(d["moving"])] if d else [""] * 4)
            else:
                row += [""] * 6
            w.writerow(row)
    else:
        w.writerow(["window", "frame", "time_ps", "distance_nm"])
        for i, p in enumerate(res["windows"]):
            w.writerow([i + 1, p["frame"], p["time"], p["distance"]])
    return out.getvalue()


def main(argv=None):
    p = argparse.ArgumentParser(prog="ecce-umbrella", description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--gmx")
    p.add_argument("--json", action="store_true")
    p.add_argument("--csv", action="store_true")
    sub = p.add_subparsers(dest="cmd", required=True)
    for name in ("windows", "extract"):
        s = sub.add_parser(name)
        s.add_argument("calc")
        s.add_argument("--spacing", type=float, default=0.1, help="nm (0.1)")
        s.add_argument("--from", dest="lo", type=float, help="first distance, nm")
        s.add_argument("--to", dest="hi", type=float, help="last distance, nm")
        if name == "extract":
            s.add_argument("--out", required=True)
    s = sub.add_parser("pack")
    s.add_argument("--out", required=True)
    s.add_argument("--archive", required=True)
    s.add_argument("--eq", help=".mdp of the first window's equilibration")
    s.add_argument("--prod", required=True)
    s.add_argument("window", nargs="+", help="number:distance:structure.gro")
    s = sub.add_parser("wham")
    s.add_argument("calcs", nargs="+")
    s.add_argument("--bins", type=int, default=200)
    s.add_argument("--temp", type=float, default=300.0)
    s.add_argument("--begin", type=float, default=0.0, help="ps to leave out, from each window's own start (0)")
    s.add_argument("--zero", choices=("end", "min", "none"), default="end")
    s.add_argument("--jacobian", action="store_true")
    s.add_argument("--noise", type=float, default=0.0,
                   help="kJ/mol: extrema closer than this to their neighbour are noise (kT)")
    s.add_argument("--support", type=float, default=SUPPORT_FRACTION,
                   help="fraction of the fullest histogram bin below which the ends are cut")
    s.add_argument("--threads", type=int, default=1)
    a = p.parse_args(argv)
    try:
        gmx = GA.find_gmx(a.gmx) if a.cmd == "wham" else None
        res = {"windows": do_windows, "extract": do_extract, "pack": do_pack, "wham": do_wham}[a.cmd](a, gmx)
    except Failure as e:
        if a.json:
            print(json.dumps({"error": str(e)}))
        else:
            sys.stderr.write("error: %s\n" % e)
        return 1
    if a.cmd == "pack":
        print(json.dumps(res))
    elif a.json:
        print(json.dumps(res, allow_nan=False, default=lambda v: None)
              if all(math.isfinite(v) for v in res.get("pmf_full", {}).get("pmf", [0]))
              else json.dumps(res).replace("Infinity", "null").replace("NaN", "null"))
    elif a.csv:
        sys.stdout.write(csv_report(res))
    else:
        sys.stdout.write(text_report(res))
    return 0


if __name__ == "__main__":
    sys.exit(main())
