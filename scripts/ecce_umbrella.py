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
  ecce-umbrella wham <window calc>... [--bins 200] [--temp K]
                     [--begin PS] [--zero end|min|none] [--jacobian]
                     [--engine own|gmx]
                     WHAM on the windows' pullx.xvg and pullf.xvg: the PMF
                     (kJ/mol) with its error from blocks of the runs, and the
                     histograms, with overlap warnings and gaps named;
                     needs no gmx (--engine gmx runs gmx wham on topol.tpr
                     and pullf.xvg instead, without errors);
                     per window the mean distance, its spread and how far
                     the mean moves from the first half to the second.
                     --begin leaves out the first PS ps of each window,
                     counted from that window's own start

A calculation's files are looked for in its Outputs folder, then in the folder
itself.  The pull coordinate comes from pullx.xvg/pullf.xvg, else from the
stored properties PULLTIME, PULLDIST and PULLFORCE.

windows and extract read the trajectory with mdanalysis, and the names
of the atoms from ecce_pp.top; gmx is asked only for a run without that file, and
by wham --engine gmx.  gmx is --gmx, else $ECCE_GROMACS, else gmx or gmx_mpi on PATH.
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
import warnings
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
    return drift_of(t, x, begin)


def drift_of(t, x, begin):
    np = _numpy()
    t, x = np.asarray(t, float), np.asarray(x, float)
    if not len(t):
        return None
    keep = t - t[0] >= begin - 1e-6
    t, x = t[keep] - t[0], x[keep]
    if len(t) < 4:
        return None
    late = t >= 0.5 * (t[0] + t[-1])
    if late.all() or not late.any():
        return None
    spread, shift = float(x.std()), float(x[late].mean() - x[~late].mean())
    return {"mean": float(x.mean()), "spread": spread, "shift": shift,
            "time": float(t[-1] - t[0]), "moving": abs(shift) > spread}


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
    order = sorted((i for i in range(len(hists)) if sum(hists[i]) > 0), key=lambda i: mean(hists[i]))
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


# --- WHAM --------------------------------------------------------------------

# Two windows sharing less than this of their histograms share almost no data.
NO_OVERLAP = 0.01
BOOTSTRAPS = 100
# A block of a run holds at least this many correlation times, and a run is
# cut into at least MIN_BLOCKS and at most MAX_BLOCKS of them.
BLOCK_TAUS, MIN_BLOCKS, MAX_BLOCKS = 10, 5, 50


def _numpy():
    try:
        import numpy
    except ImportError:
        raise Failure("WHAM needs numpy for Python (package python3-numpy)")
    return numpy


def read_table(path):
    """The first two columns of an .xvg file; a last line cut short is dropped."""
    np = _numpy()
    with open(path, "rb") as f:
        lines = f.read().splitlines()
    rows = [l for l in lines if l.strip() and l.lstrip()[:1] not in (b"@", b"#", b"&")]
    if not rows:
        return np.zeros(0), np.zeros(0)
    n = len(rows[0].split())
    if len(rows[-1].split()) != n:
        rows.pop()
    try:
        v = np.array(b" ".join(rows).split(), dtype=float).reshape(len(rows), n)
    except ValueError:
        raise Failure("%s cannot be read as a table of numbers" % os.path.basename(path))
    if n < 2:
        return np.zeros(0), np.zeros(0)
    v = v[np.isfinite(v[:, 0]) & np.isfinite(v[:, 1])]
    return v[:, 0], v[:, 1]


def read_mdp(calc):
    """The settings of the window's .mdp, names in the form pull-coord1-k."""
    for name in (os.path.join("Inputs", "gromacs.mdp"), os.path.join("Outputs", "gromacs.mdp"),
                 "gromacs.mdp", "mdout.mdp"):
        try:
            with open(os.path.join(calc, name), errors="replace") as f:
                text = f.read()
        except OSError:
            continue
        out = {}
        for line in text.splitlines():
            k, eq, v = line.split(";", 1)[0].partition("=")
            if eq:
                out[k.strip().lower().replace("_", "-")] = v.strip()
        return out
    return {}


def _number(settings, key):
    try:
        return float(settings.get(key, "").split()[0])
    except (IndexError, ValueError):
        return None


def spring(tx, x, tf, f, mdp):
    """-> (force constant, centre, reason it is not known).

    The force is k (centre - x), so the run's own numbers give both; the .mdp
    may leave the centre to grompp (pull-coord1-start = yes) or be edited
    after the run, and is used only where there are no distances."""
    np = _numpy()
    if len(x) and len(f):
        if len(tx) == len(tf) and np.allclose(tx, tf, atol=1e-3):
            a, b = x, f
        else:
            _, i, j = np.intersect1d(np.round(tx, 3), np.round(tf, 3), return_indices=True)
            a, b = x[i], f[j]
        if len(a) > 2 and a.std() > 0 and b.std() > 0:
            slope = ((a - a.mean()) * (b - b.mean())).mean() / a.var()
            rest = b - b.mean() - slope * (a - a.mean())
            if slope < 0 and rest.std() < 0.02 * b.std():
                return -slope, a.mean() - b.mean() / slope, ""
    if _number(mdp, "pull-coord1-rate"):
        return None, None, "its spring moves (the pull rate is not 0)"
    k, centre = _number(mdp, "pull-coord1-k"), _number(mdp, "pull-coord1-init")
    if k and centre is not None and mdp.get("pull-coord1-start", "no").lower() != "yes":
        return k, centre, ""
    return None, None, ("its spring is not known: the forces do not follow the distances"
                        if len(x) and len(f) else
                        "its spring is not known: there are no distances (pullx.xvg)")


def read_window(calc, begin):
    """One window as a dict; "why" says why it cannot be used."""
    np = _numpy()
    none = np.zeros(0)
    w = {"why": "", "x": none, "drift": None, "mdp": read_mdp(calc)}
    px, pf = GA.find_file(calc, "pullx.xvg"), GA.find_file(calc, "pullf.xvg")
    if px or pf:
        tx, x = read_table(px) if px else (none, none)
        tf, f = read_table(pf) if pf else (none, none)
    else:
        def prop(name):
            return np.array(_prop_vector(calc, name) or [])
        tx, x, f = prop("PULLTIME"), prop("PULLDIST"), prop("PULLFORCE")
        tf = tx
        x, f = [v if len(v) == len(tx) else none for v in (x, f)]
        if not len(x):
            tx = none
    if not len(x) and not len(f):
        w["why"] = "it has no pull data"
        return w
    k, centre, w["why"] = spring(tx, x, tf, f, w["mdp"])
    if len(x):
        w["drift"] = drift_of(tx, x, begin)
    if w["why"]:
        return w
    t = tx
    if not len(x):
        t, x = tf, centre - f / k
    keep = t - t[0] >= begin - 1e-6
    if keep.sum() < 2:
        w["why"] = ("nothing is left of it: it is %g ps long, and the first %g ps are to be "
                    "left out" % (t[-1] - t[0], begin))
        return w
    w.update(k=k, centre=centre, x=x[keep], dt=(t[-1] - t[0]) / max(1, len(t) - 1))
    return w


def correlation_time(x, dt):
    """Integrated correlation time, summed as far as five times itself."""
    np = _numpy()
    d = x - x.mean()
    if not d.any():
        return dt
    size = 2 ** int(math.ceil(math.log(2 * len(d), 2)))
    p = np.fft.rfft(d, size)
    c = np.fft.irfft(p * p.conj(), size)[:len(d)]
    c /= c[0]
    tau = 0.5 + np.cumsum(c[1:])
    enough = np.nonzero(np.arange(1, len(tau) + 1) >= 5 * tau)[0]
    return dt * max(0.5, tau[enough[0]] if len(enough) else tau.max())


def first_guess(windows, kt):
    """The windows' free energies from the mean force of each spring."""
    np = _numpy()
    mean = np.array([w["x"].mean() for w in windows])
    push = np.array([w["k"] * (w["centre"] - w["x"].mean()) for w in windows])
    f = np.zeros(len(windows))
    order = np.argsort(mean)
    a = 0.0
    for n, i in enumerate(order):
        if n:
            h = order[n - 1]
            a += 0.5 * (push[h] + push[i]) * (mean[i] - mean[h])
        f[i] = (a + 0.5 * push[i] ** 2 / windows[i]["k"]) / kt
    return f - f[0]


def solve_wham(counts, bias, f):
    """The WHAM equations by Newton's method on their convex function.

    counts: windows x bins; bias: the springs' energies in kT, same shape.
    The usual repeated substitution slows down with the number of windows and
    then stops before it is done.  -> (free energies, -ln P per bin, last
    change in kT); nan where no window has data."""
    np = _numpy()
    total = counts.sum(0)
    has = total > 0
    c, u, n = total[has], bias[:, has], counts.sum(1)

    def logsum(f):
        e = f[:, None] - u + np.log(n)[:, None]
        top = e.max(0)
        return e, top + np.log(np.exp(e - top).sum(0))

    def value(f, ls):
        return (c * ls).sum() - (n * f).sum()

    e, ls = logsum(f)
    now, change = value(f, ls), float("inf")
    for _ in range(200):
        w = np.exp(e - ls)
        wc = w * c
        grad = wc.sum(1) - n
        hess = np.diag(wc.sum(1)) - wc @ w.T
        step = np.zeros(len(f))
        step[1:] = np.linalg.lstsq(hess[1:, 1:], -grad[1:], rcond=1e-14)[0]
        # far from the solution a full step can overshoot
        size = min(1.0, 5.0 / max(np.abs(step).max(), 1e-300))
        while True:
            g = f + size * step
            e, ls = logsum(g)
            new = value(g, ls)
            if new <= now + 1e-9 * abs(now) or size < 1e-6:
                break
            size *= 0.5
        f, now, change = g, new, np.abs(step).max()
        if change < 1e-6:
            break
    out = np.full(len(total), np.nan)
    out[has] = ls - np.log(c)
    return f, out, change


def block_replicas(windows, bias, edges, f):
    """PMFs in kT from runs put together again from randomly drawn blocks."""
    np = _numpy()
    bins = len(edges) - 1
    rng = np.random.default_rng(1146)
    blocks = []
    for w in windows:
        x, nb = w["x"], w["blocks"]
        row = np.arange(len(x)) * nb // len(x)
        blocks.append(np.bincount(row * bins + w["bin"], minlength=nb * bins)
                      .reshape(nb, bins).astype(float))
    out = []
    for _ in range(BOOTSTRAPS):
        # nb - 1 of nb blocks, scaled up: an unbiased spread also for few blocks
        c = np.array([rng.multinomial(len(b) - 1, np.full(len(b), 1.0 / len(b))) @ b
                      * (len(b) / (len(b) - 1.0)) for b in blocks])
        out.append(solve_wham(c, bias, f)[1])
    return np.array(out)


def gap_notes(counts, means):
    """Groups of windows that share no data with each other, in words."""
    np = _numpy()
    p = counts / counts.sum(1)[:, None]
    order = list(np.argsort(means))
    group = {i: i for i in order}
    for a, i in enumerate(order):
        for j in order[a + 1:]:
            if group[i] != group[j] and np.minimum(p[i], p[j]).sum() >= NO_OVERLAP:
                old, new = group[j], group[i]
                for m in order:
                    if group[m] == old:
                        group[m] = new
    gaps = ["%.3f and %.3f nm" % (means[i], means[j]) for i, j in zip(order, order[1:])
            if group[i] != group[j]]
    if not gaps:
        return []
    return ["Gap%s between the windows at %s: they share almost no data, so the height of the PMF "
            "on one side against the other is not known. Add windows there"
            % ("" if len(gaps) == 1 else "s", ", at ".join(gaps))]


def _list(numbers):
    t = [str(n) for n in numbers]
    return t[0] if len(t) == 1 else ", ".join(t[:-1]) + " and " + t[-1]


def own_wham(a, calcs):
    np = _numpy()
    windows, notes = [], []
    for i, c in enumerate(calcs):
        if sys.stderr.isatty() or a.progress:
            sys.stderr.write("reading window %d of %d\n" % (i + 1, len(calcs)))
        w = read_window(c, a.begin)
        w["number"] = i + 1
        windows.append(w)
        if w["why"]:
            notes.append("Window %d (%s) is not used: %s"
                         % (i + 1, os.path.basename(c.rstrip("/")), w["why"]))
    used = [w for w in windows if not w["why"]]
    if len(used) < 2:
        more = ". And %d more" % (len(notes) - 2) if len(notes) > 2 else ""
        raise Failure("WHAM needs at least two windows with data. " + ". ".join(notes[:2]) + more)
    ran = sorted({v for v in (_number(w["mdp"], "ref-t") for w in used) if v})
    if a.temp is None:
        a.temp = ran[0] if ran else 300.0
        if not ran:
            notes.append("The temperature of the runs is not known: 300 K is used")
    if any(abs(v - a.temp) > 0.5 for v in ran):
        notes.append("The windows ran at %s K, and WHAM used %g K"
                     % (_list("%g" % v for v in ran), a.temp))
    kt = R_KJ * a.temp
    lo, hi = min(w["x"].min() for w in used), max(w["x"].max() for w in used)
    if not hi > lo:
        raise Failure("the distance is the same in all windows")
    edges = np.linspace(lo, hi, a.bins + 1)
    mid = 0.5 * (edges[1:] + edges[:-1])
    for w in used:
        w["bin"] = np.minimum(((w["x"] - lo) / (hi - lo) * a.bins).astype(int), a.bins - 1)
    counts = np.array([np.bincount(w["bin"], minlength=a.bins) for w in used], dtype=float)
    bias = np.array([0.5 * w["k"] * (mid - w["centre"]) ** 2 / kt for w in used])
    if sys.stderr.isatty() or a.progress:
        sys.stderr.write("WHAM on %d windows\n" % len(used))
    f, y, change = solve_wham(counts, bias, first_guess(used, kt))
    if change > 1e-4:
        notes.append("WHAM did not settle: the last change was %.2g kT" % change)
    notes += gap_notes(counts, [w["x"].mean() for w in used])

    for w in used:
        w["tau"] = correlation_time(w["x"], w["dt"])
        n = len(w["x"])
        most = int(n * w["dt"] / (BLOCK_TAUS * w["tau"]))
        w["short"] = most < MIN_BLOCKS
        w["blocks"] = min(max(most, MIN_BLOCKS), MAX_BLOCKS)
    replicas, text = None, ""
    if min(len(w["x"]) for w in used) >= 2 * MIN_BLOCKS:
        replicas = kt * block_replicas(used, bias, edges, f)
        size = [len(w["x"]) * w["dt"] / w["blocks"] for w in used]
        def span(v, form):
            lo, hi = form % min(v), form % max(v)
            return lo if lo == hi else "%s to %s" % (lo, hi)
        text = ("one standard deviation, from %s blocks per window of %s ps; the distances are "
                "correlated over up to %.3g ps" % (span([w["blocks"] for w in used], "%d"),
                                                   span(size, "%.3g"), max(w["tau"] for w in used)))
        short = [w["number"] for w in used if w["short"]]
        if short:
            text += (". Window%s %s %s too short for independent blocks: the true error is larger"
                     % ("" if len(short) == 1 else "s", _list(short),
                        "is" if len(short) == 1 else "are"))
    hists, rows = [], iter(counts.tolist())
    for w in windows:
        hists.append([0.0] * a.bins if w["why"] else next(rows))
    return {"x": mid.tolist(), "y": (kt * (y - np.nanmin(y))).tolist(),
            "hist": [mid.tolist()] + hists, "notes": notes, "replicas": replicas,
            "error_text": text, "drift": [w["drift"] for w in windows],
            "springs": [None if w["why"] else {"k": float(w["k"]), "centre": float(w["centre"])}
                        for w in windows],
            "commands": ["ECCE's own WHAM on pullx.xvg and pullf.xvg of each window"]}


def add_errors(res, own, lo, hi, zero_bins, a):
    """Errors of the shown profile, of its extrema and of the barriers.

    An error belongs to a difference: here to the profile's zero, for a
    barrier to the deepest minimum."""
    np = _numpy()
    r = own["replicas"]
    if a.zero == "none":
        zero_bins = list(range(lo, hi + 1))
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", RuntimeWarning)   # bins empty in every replica
        r = r - np.nanmean(r[:, zero_bins], axis=1)[:, None]

        def spread(v):
            v = v[np.isfinite(v)]
            return float(v.std(ddof=1)) if len(v) >= BOOTSTRAPS // 2 else float("nan")
        err = [spread(r[:, i]) for i in range(len(own["x"]))]
        res["pmf"]["error"] = err[lo:hi + 1]
        res["pmf_full"]["error"] = [e if lo <= i <= hi else float("nan")
                                    for i, e in enumerate(err)]
        at = {x: i for i, x in enumerate(own["x"])}
        g = res["global_minimum"]
        for e in res["extrema"] + res["minima"] + res["maxima"] + ([g] if g else []):
            e["error"] = err[at[e["distance"]]]
        for b in res["barriers"]:
            b["error"] = spread(r[:, at[b["distance"]]] - r[:, at[g["distance"]]])
    good = [e for e in res["pmf"]["error"] if math.isfinite(e)]
    if good:
        res["error_text"] = "Error of the PMF: up to %.2f kJ/mol (%s)" % (max(good), own["error_text"])


def gmx_wham(a, gmx, calcs):
    """The same from `gmx wham`: no errors, and one bad window stops it."""
    if a.temp is None:
        a.temp = _number(read_mdp(calcs[0]), "ref-t") or 300.0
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
    return {"x": prof[0], "y": prof[1], "hist": hist, "notes": [], "replicas": None,
            "error_text": "", "drift": [window_drift(c, a.begin) for c in calcs],
            "springs": [None] * len(calcs), "commands": [" ".join(c) for c in g.commands]}


def do_wham(a, gmx):
    calcs = [GA.calc_dir(c) for c in a.calcs]
    if len(calcs) < 2:
        raise Failure("WHAM needs at least two windows")
    if not (math.isfinite(a.begin) and a.begin >= 0):
        raise Failure("the time to leave out must be 0 ps or more")
    if a.bins < 10:
        raise Failure("the number of bins must be 10 or more")
    if a.temp is not None and not (math.isfinite(a.temp) and a.temp > 0):
        raise Failure("the temperature must be more than 0 K")
    got = gmx_wham(a, gmx, calcs) if a.engine == "gmx" else own_wham(a, calcs)
    x, y, hist = got["x"], got["y"], got["hist"]
    lo, hi = supported_range(x, hist[0], hist[1:], a.support)
    if a.jacobian:
        # distance geometry: remove the 4 pi r^2 volume term, W(r) = A(r) + 2RT ln r
        y = [v + 2 * R_KJ * a.temp * math.log(r) if r > 0 else v for r, v in zip(x, y)]
    tx, ty = x[lo:hi + 1], y[lo:hi + 1]
    finite = [v for v in ty if math.isfinite(v)]
    z = 0.0
    zero_bins = [lo + i for i, v in enumerate(ty) if finite and v == min(finite)]
    if a.zero == "end" and finite:
        last = max(1, len(ty) // 20)
        zero_bins = list(range(hi + 1 - last, hi + 1))
        ref = [v for v in ty[-last:] if math.isfinite(v)]
        z = sum(ref) / len(ref) if ref else 0.0
    elif a.zero == "min" and finite:
        z = min(finite)
    y = [v - z for v in y]
    tx, ty = x[lo:hi + 1], y[lo:hi + 1]
    noise = a.noise if a.noise > 0 else R_KJ * a.temp
    summ = summarise(tx, ty, noise)
    ov = overlaps(hist[0], hist[1:])
    thin = ["windows %d and %d barely overlap near %.3f nm (%.0f %%): add a window there"
            % (o["from"], o["to"], o["at"], 100 * o["overlap"])
            for o in ov if o["overlap"] < MIN_OVERLAP]
    drift = got["drift"]
    res = {"analysis": "wham", "engine": a.engine, "notes": got["notes"], "error_text": "",
            "springs": got["springs"], "windows": calcs, "temperature": a.temp,
            "begin": a.begin, "drift": drift, "moving": moving_sentence(drift),
            "jacobian": a.jacobian, "zero": a.zero, "noise": noise,
            "pmf": {"distance": tx, "pmf": ty, "unit": "kJ/mol"},
            "pmf_full": {"distance": x, "pmf": y},
            "supported": {"from": x[lo], "to": x[hi]},
            "histograms": {"distance": hist[0], "counts": hist[1:]},
            "overlap": ov, "extrema": summ["all"], "minima": summ["minima"],
            "maxima": summ["maxima"], "global_minimum": summ["global_minimum"],
            "barriers": summ["barriers"], "depth": summ["depth"],
            "warnings": thin, "commands": got["commands"]}
    if got["replicas"] is not None and finite:
        add_errors(res, got, lo, hi, zero_bins, a)
    return res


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
        def pm(e):
            v = e.get("error")
            return " +- %.2f" % v if v is not None and math.isfinite(v) else ""
        g = res["global_minimum"]
        for m in res["minima"]:
            out.write("minimum  %.3f nm  %8.2f%s kJ/mol%s\n" % (m["distance"], m["pmf"], pm(m),
                      "  (deepest)" if g and m["distance"] == g["distance"] else ""))
        for m in res["barriers"]:
            out.write("maximum  %.3f nm  %8.2f kJ/mol  barrier %.2f%s kJ/mol above the deepest "
                      "minimum\n" % (m["distance"], m["pmf"], m["height"], pm(m)))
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
        if res["error_text"]:
            out.write(res["error_text"] + "\n")
        for w in res["notes"]:
            out.write("note: %s\n" % w)
        for w in res["warnings"]:
            out.write("warning: %s\n" % w)
    return out.getvalue()


def csv_report(res):
    out = io.StringIO()
    w = csv.writer(out)
    if res["analysis"] == "wham":
        # the full profile and every extremum; the panel shows the supported part
        n = len(res["histograms"]["counts"])
        w.writerow(["distance_nm", "pmf_kJ_per_mol", "pmf_error_kJ_per_mol", "supported", "extremum", "significant"] +
                   ["hist_%d" % (i + 1) for i in range(n)] +
                   ["window", "left_out_ps", "mean_nm", "spread_nm", "shift_nm", "still_moving"])
        hx = res["histograms"]["distance"]
        ext = {e["distance"]: e for e in res["extrema"]}
        lo, hi = res["supported"]["from"], res["supported"]["to"]
        # one table: the windows' own columns stand beside the first rows
        px, py = res["pmf_full"]["distance"], res["pmf_full"]["pmf"]
        pe = res["pmf_full"].get("error", [])
        for i in range(max(len(px), len(res["drift"]))):
            if i < len(px):
                e = ext.get(px[i])
                row = [px[i], py[i] if math.isfinite(py[i]) else "",
                       pe[i] if i < len(pe) and math.isfinite(pe[i]) else "", int(lo <= px[i] <= hi), e["kind"] if e else "",
                       (int(e["significant"]) if e else "")]
            else:
                row = [""] * 6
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


def plain(v):
    """For JSON, which has no nan: null for a number that is not one."""
    if isinstance(v, dict):
        return {k: plain(x) for k, x in v.items()}
    if isinstance(v, (list, tuple)):
        return [plain(x) for x in v]
    return None if isinstance(v, float) and not math.isfinite(v) else v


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
    s.add_argument("--temp", type=float, help="K (the runs' ref-t)")
    s.add_argument("--engine", choices=("own", "gmx"), default="own",
                   help="ECCE's own WHAM, or gmx wham, which needs topol.tpr (own)")
    s.add_argument("--progress", action="store_true", help="say on stderr what is being read")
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
        gmx = GA.find_gmx(a.gmx) if a.cmd == "wham" and a.engine == "gmx" else None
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
        print(json.dumps(plain(res), allow_nan=False))
    elif a.csv:
        sys.stdout.write(csv_report(res))
    else:
        sys.stdout.write(text_report(res))
    return 0


if __name__ == "__main__":
    sys.exit(main())
