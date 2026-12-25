"""Shared byte-preserving tables and state for ORCA scan/IRC/NMR/EPR readers."""
import io
import os
import re
import sys

from xtb_parse import configure_streams, fields, number


def search(pattern, text, flags=0):
    return re.search(pattern, text, re.ASCII | flags)


def numeric(value, integer=False):
    return number(value.decode("utf-8", "replace"), integer)


def words(text):
    # Latin-1 is a reversible view of Perl's bytes, including invalid UTF-8.
    return [v.encode("latin-1") for v in fields(text.decode("latin-1"))]


def read(path):
    try:
        with open(path, encoding="utf-8", errors="replace", newline="\n") as stream:
            return stream.buffer.read()
    except OSError:
        return b""


def write(path, text, mode="wb"):
    try:
        with open(path, mode) as stream:
            stream.write(text)
        return True
    except OSError:
        return False


def lines(text):
    # Unlike splitlines(), Perl only splits records at LF.
    return io.BytesIO(text).readlines()


def read_lines(path):
    return [v.rstrip(b"\n") for v in lines(read(path)) if v.rstrip(b"\n")]


def emit(text):
    sys.stdout.buffer.write(text)


def decimal(value):
    # Perl's default NV stringification uses fifteen significant digits.
    return ("%.15g" % (value if value else 0)).encode("ascii")


def frame(key, coord, labels=None, units=False):
    if labels is None:
        labels = b"".join(b" %d-X" % i for i in range(1, len(coord) + 1))
    emit(b"key: " + key + b"\nsize:\n1 %d 3\nrowlabels:\n" % len(coord) +
         labels + b"\ncolumnlabels:\nX Y Z\nvalues:\n" + b"\n".join(coord) +
         (b"\nunits:\nAngstrom" if units else b"") + b"\nEND\n")


def vectors(prefix, pts):
    for suffix, column, units in ((b"COORD", 0, b"Point"), (b"ENERGY", 1, b"Hartree")):
        emit(b"key: " + prefix + suffix + b"\nsize: \n%d\nvalues: \n" % len(pts) +
             b"\n".join(p[column] if len(p) > column else b"" for p in pts) +
             b"\nunits:\n" + units + b"\nEND\n")


def main(name):
    configure_streams()
    args = sys.argv[1:] + ["", ""]
    key, runtype = args[:2]
    # Follow offsets and captured fields must retain their original bytes;
    # decoding with replacement would change both length and output values.
    data = sys.stdin.buffer.read()
    globals()[name.replace(".", "_")](key, runtype, data)
    sys.stdout.buffer.flush()


def orca_scangeom(key, runtype, data):
    if not search(r"Geo", runtype, re.I):
        return
    frames, skip = [[]], 2
    for line in lines(data):
        if search(rb"^\s*>\s*$", line):
            frames.append([])
            skip = 2
            continue
        if skip:
            skip -= 1  # atom count, comment line
            continue
        m = search(rb"^\s*[A-Za-z]+\S*\s+(\S+)\s+(\S+)\s+(\S+)", line)
        if m:
            frames[-1].append(b" " + b" ".join(m.groups()))
    for coords in frames:
        if coords:
            frame(b"SCANGEOM", coords, units=True)


def orca_ircgeom(key, runtype, data, wanted=r"IRC"):
    if not search(wanted, runtype, re.I):
        return
    # The monitor followed the _F/_B files during the run (orca.irctrj): every
    # frame is stored already, and a time series cannot be replaced.
    if os.path.exists(os.path.join(key, "orcaIrcFrames")):
        return
    source = iter(lines(data))
    for line in source:
        m = search(rb"^\s*(\d+)\s*$", line)
        if not m:
            break
        raw_n = m.group(1)
        n = numeric(raw_n, True)
        next(source, b"")  # comment line
        coord = []
        for _ in range(n):
            m = search(rb"^\s*\S+\s+(\S+)\s+(\S+)\s+(\S+)", next(source, b""))
            if not m:
                break
            coord.append(b" " + b" ".join(m.groups()))
        if len(coord) == n:
            # Preserve leading zeroes in the count, as the XYZ reader did.
            labels = b"".join(b" %d-X" % i for i in range(1, n + 1))
            emit(b"key: IRCGEOM\nsize:\n1 " + raw_n + b" 3\nrowlabels:\n" + labels +
                 b"\ncolumnlabels:\nX Y Z\nvalues:\n" + b"\n".join(coord) + b"\nEND\n")


def orca_nebgeom(key, runtype, data):
    # The converged path of NEB/NEB-CI/NEB-TS is one xyz frame per image
    # (<input>_MEP_trj.xyz); it goes to the IRC Path panel's IRCGEOM.
    orca_ircgeom(key, runtype, data, r"NEB")


def orca_nebpath(key, runtype, data):
    # The final "PATH SUMMARY" table: "image [dist] E(Eh) dE max(Fp) RMS(Fp)".
    # The extra "TS" row of NEB-TS is the interpolated saddle point, not an
    # image of the path, so it is left out and the rows match the xyz frames.
    if not search(r"NEB", runtype, re.I):
        return
    energy = []
    for line in lines(data):
        m = search(rb"^\s*\d+\s+(?:\d+\.\d+\s+)?(-\d+\.\d+)\s+-?\d+\.\d+\s+\d+\.\d+\s+\d+\.\d+", line)
        if m:
            energy.append(m.group(1))
    if len(energy) >= 2:
        vectors(b"IRC", [(str(i).encode("ascii"), e) for i, e in enumerate(energy)])


def orca_scan(key, runtype, data):
    if not search(r"Geo", runtype, re.I):
        return
    coord, energy = [], []
    for line in lines(data):
        m = search(rb"^\s*(-?\d+\.\d+)\s+(-?\d+\.\d+)\s*$", line)
        if m:
            coord.append(("%.5f" % numeric(m.group(1))).encode("ascii"))
            energy.append(m.group(2))
    if len(coord) < 2:
        return
    bond = None
    for line in lines(read("orca.orcain")):
        m = search(rb"^\s*Scan\s+([BAD])\b", line, re.I)
        if m:
            bond = m.group(1).upper() == b"B"
    if bond is None:
        bond = not any(abs(numeric(c)) >= 10 for c in coord)
    for name, values, units in ((b"SCANCOORD", coord, b"Angstrom" if bond else b"Degree"),
                                (b"SCANENERGY", energy, b"Hartree")):
        emit(b"key: " + name + b"\nsize: \n%d\nvalues: \n" % len(values) +
             b"\n".join(values) + b"\nunits:\n" + units + b"\nEND\n")


def orca_rigidscan(key, runtype, data):
    """Rigid scan (#818): one job per structure, each echoed with a
    "# ecce-rigid-scan <kind> <value>" comment. Energy and structure of every
    finished job."""
    if not search(r"Energy", runtype, re.I):
        return
    # ORCA echoes every job's input before the first one runs, so the echoed
    # values come first; energies and structures follow in job order.
    values, kind, jobs, atoms = [], None, [], None
    for line in lines(data):
        m = search(rb"^\|\s*\d+>\s*#\s*ecce-rigid-scan\s+(\w+)\s+(\S+)", line)
        if m and not any(j[1] for j in jobs):
            kind = m.group(1).lower()
            values.append(("%.5f" % numeric(m.group(2))).encode("ascii"))
            continue
        if not values or search(rb"^\|\s*\d+>", line):
            continue
        if not jobs or jobs[-1][0] is not None:
            jobs.append([None, []])
        if search(rb"^CARTESIAN COORDINATES \(ANGSTROEM\)", line):
            atoms = not jobs[-1][1]
            continue
        if atoms:
            m = search(rb"^\s*[A-Za-z]\w*\s+(-?\d+\.\d+)\s+(-?\d+\.\d+)\s+(-?\d+\.\d+)\s*$", line)
            if m:
                jobs[-1][1].append(b" " + b" ".join(m.groups()))
            elif jobs[-1][1]:
                atoms = False
            continue
        m = search(rb"^FINAL SINGLE POINT ENERGY\s+(-?\d+\.\d+)", line)
        if m:
            jobs[-1][0] = m.group(1)
    points = [[values[i], j[0], j[1]] for i, j in enumerate(jobs) if i < len(values) and j[0] is not None]
    if not points:
        return
    units = b"Angstrom" if kind == b"bond" else b"Degree"
    for name, column, unit in ((b"SCANCOORD", 0, units), (b"SCANENERGY", 1, b"Hartree")):
        emit(b"key: " + name + b"\nsize: \n%d\nvalues: \n" % len(points) +
             b"\n".join(p[column] for p in points) + b"\nunits:\n" + unit + b"\nEND\n")
    for p in points:
        if p[2]:
            frame(b"SCANGEOM", p[2], units=True)


def orca_irc(key, runtype, data):
    if not search(r"IRC", runtype, re.I):
        return
    energy, ts = [], None
    for line in lines(data):
        m = search(rb"^\s*\d+\s+(-?\d+\.\d+)\s+-?\d+\.\d+\s+\d+\.\d+\s+\d+\.\d+(\s+<=\s*TS)?", line)
        if m:
            if m.group(2) is not None:
                ts = len(energy)
            energy.append(m.group(1))
    if ts is None or len(energy) < 2:
        return
    pts = [(str(i - ts).encode("ascii"), e) for i, e in enumerate(energy)]
    # Structures stored live (orca.irctrj) are in run order: the points the same,
    # in the order orca.ircpoint received them, then any it missed.
    if os.path.exists(os.path.join(key, "orcaIrcFrames")):
        rank = {}
        for line in lines(read(os.path.join(key, "orcaIrcPoints"))):
            row = words(line)
            if row and row[0] not in rank:
                rank[row[0]] = len(rank)
        def order(p):
            x = numeric(p[0])
            return rank.get(p[0], 1e6 + (x if x >= 0 else 1e5 - x))
        pts.sort(key=order)
    vectors(b"IRC", pts)


def orca_geomtrace(key, runtype, data):
    # A GOAT job prints only its first optimisation; the trace is the ensemble.
    if "GOAT" in runtype:
        return
    coord, symbols = [], []
    for line in lines(data):
        m = search(rb"^\s*([A-Za-z]{1,2})\s+(-?\d+\.\d+)\s+(-?\d+\.\d+)\s+(-?\d+\.\d+)", line)
        if not m:
            break
        symbols.append(m.group(1))
        coord.append(b" " + b" ".join(m.groups()[1:]))
    # An IRC's TS: the last block before the path, the first live frame (orca.irctrj).
    if coord and search(r"IRC", runtype, re.I):
        write(os.path.join(key, "orcaIrcXyz"), b"".join(
            s + c + b"\n" for s, c in zip(symbols, coord)))
    if coord:
        # orca.energy stores a trace energy only for a structure sent here.
        write(os.path.join(key, "orcaTraceStep"), b"")
        labels = b"".join(b" %d-" % i + s for i, s in enumerate(symbols, 1))
        frame(b"GEOMTRACE", coord, labels, True)


def property_vector(name, labels, values, size=None):
    emit(b"key: " + name + b"\nsize:\n%d\nrowlabels:\n" % (len(labels) if size is None else size) +
         b" ".join(labels) + b"\nvalues:\n" + b" ".join(values) + b"\nunits:\nppm\nEND\n")


def orca_isoshield(key, runtype, data):
    labels, iso, aniso = [], [], []
    for line in lines(data):
        m = search(rb"^\s*(\d+)\s+(\S+)\s+(-?\d+\.\d+)\s+(-?\d+\.\d+)", line)
        if m:
            labels.append(m.group(1) + b"-" + m.group(2))
            iso.append(m.group(3))
            aniso.append(m.group(4))
    if labels:
        property_vector(b"ISOSHIELD", labels, iso)
        property_vector(b"ANISOSHIELD", labels, aniso)


def orca_shieldtensor(key, runtype, data):
    labels, tensor, eigvals = [], [], []
    nucleus, element = b"", b""
    source = iter(lines(data))
    for line in source:
        m = search(rb"^\s*Nucleus\s+(\d+)(\S+?)\s*:", line)
        if m:
            nucleus, element = m.groups()
        elif search(rb"^Total shielding tensor \(ppm\):", line):
            labels.append(nucleus + b"-" + element)
            for _ in range(3):
                m = search(rb"(-?\d+\.\d+)\s+(-?\d+\.\d+)\s+(-?\d+\.\d+)", next(source, b""))
                if m:
                    tensor.extend(m.groups())
        else:
            m = search(rb"^\s*Total\s+(-?\d+\.\d+)\s+(-?\d+\.\d+)\s+(-?\d+\.\d+)\s+iso=", line)
            if m:
                eigvals.extend(m.groups())
    if labels:
        property_vector(b"SHIELDTENSOR", [l + s for l in labels for s in
                        (b"-XX", b"-XY", b"-XZ", b"-YX", b"-YY", b"-YZ", b"-ZX", b"-ZY", b"-ZZ")], tensor)
        property_vector(b"SHIELDEIGVAL", [l + b"-%d" % i for l in labels for i in (1, 2, 3)], eigvals)


def orca_epr(key, runtype, data):
    # Keep nuclear labels: EPR output may contain only a subset of the atoms.
    num = rb"([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[EeDd][+-]?\d+)?)"
    g, a, q = [], [], []
    nucleus = cq = scale = None
    in_q = g_done = a_done = False
    for line in lines(data):
        if not line.endswith(b"\n"):
            continue
        gm = search(rb"^\s*g\(tot\)\s+" + num + rb"\s+" + num + rb"\s+" + num + rb"\s+iso=\s*" + num + rb"\s*$", line, re.I)
        nm = search(rb"^\s*Nucleus\s+(\d+)\s*([A-Z][a-z]?)\s*:", line)
        am = search(rb"^\s*A\(Tot\)\s+" + num + rb"\s+" + num + rb"\s+" + num + rb"\s+A\(iso\)=\s*" + num + rb"\s*$", line, re.I)
        cm = search(rb"^\s*e\*\*2qQ\s*=\s*" + num + rb"\s+MHz\s*$", line)
        sm = search(rb"^\s*e\*\*2qQ/\(4I\*\(2I-1\)\)\s*=\s*" + num + rb"\s+MHz\s*$", line)
        em = search(rb"^\s*eta\s*=\s*" + num + rb"\s*$", line)
        if gm:
            g = list(gm.groups())
        elif nm:
            nucleus = b"-".join(nm.groups())
            cq = scale = None
            in_q = False
        elif nucleus is not None and am:
            a.append([nucleus] + list(am.groups()))
        elif search(rb"^\s*Quadrupole tensor eigenvalues \(in MHz;", line):
            in_q = True
        elif in_q and cm:
            cq = cm.group(1)
        elif in_q and sm:
            scale = sm.group(1)
        elif in_q and em:
            if nucleus is not None and cq is not None and scale is not None:
                # ORCA prints Cq and its spin-Hamiltonian prefactor, not Q's three
                # eigenvalues. Use the convention printed immediately below them.
                k = numeric(scale.replace(b"d", b"e").replace(b"D", b"E"))
                e = numeric(em.group(1).replace(b"d", b"e").replace(b"D", b"E"))
                q.append([nucleus, cq] + [decimal(v) for v in (-k*(1-e), -k*(1+e), 2*k)])
            in_q = False
        if search(rb"^\s*EPR g-tensor done in", line):
            g_done = True
        if search(rb"^\s*Hyperfine and quadrupole coupling calculation done in", line):
            a_done = True
    # A post-mode replay may end halfway through a nucleus. Do not publish a
    # partial table as though it represented the requested set of nuclei.
    if g_done and len(g) == 4:
        table(b"EPRG", b"NA", [b"g1", b"g2", b"g3", b"g_iso"], [[b"g"] + g])
    if a_done:
        table(b"EPRA", b"MHz", [b"A1_MHz", b"A2_MHz", b"A3_MHz", b"A_iso_MHz"], a)
        table(b"EPRQ", b"MHz", [b"Cq_MHz", b"Q1_MHz", b"Q2_MHz", b"Q3_MHz"], q)


def table(key, units, columns, rows):
    if not rows:
        return
    emit(b"key: " + key + b"\nsize:\n%d %d\nrowlabels:\n" % (len(rows), len(columns)) +
         b" ".join(r[0] for r in rows) + b"\ncolumnlabels:\n" + b" ".join(columns) +
         b"\nvalues:\n" + b"".join(b" ".join(r[1:]).replace(b"d", b"e").replace(b"D", b"E") +
                                     b"\n" for r in rows) + b"units:\n" + units + b"\nEND\n")


def points(key):
    return [words(line) for line in read_lines(os.path.join(key, "orcaIrcPoints"))]


def orca_ircpoint(key, runtype, data):
    if not search(r"IRC", runtype, re.I):
        return
    source = lines(data)
    if not source:
        return
    line = source[0]
    banner = search(rb"^\s*\*\s+(FORWARD|BACKWARD) IRC\s+\*", line)
    row = search(rb"^\s+(\d+)\s+(-\d+\.\d+)\s+-?\d+\.\d+\s+\d+\.\d+\s+\d+\.\d+\s*$", line)
    path = os.path.join(key, "orcaIrcPoints")
    if banner:
        direction = banner.group(1)
        old = read_lines(os.path.join(key, "orcaIrcDir"))
        write(os.path.join(key, "orcaIrcDir"), direction + b"\n")
        # A backward run after a forward one continues the same path.
        if not (direction == b"BACKWARD" and old and old[0] == b"FORWARD"):
            try:
                os.remove(path)
            except OSError:
                pass
            ts = read_lines(os.path.join(key, "orcaIrcE"))
            if not ts:
                return
            write(path, b"0 " + ts[0] + b"\n")
    elif row:
        k, energy = row.groups()
        direction = read_lines(os.path.join(key, "orcaIrcDir"))
        if not direction:
            return
        sign = -1 if direction[0] == b"BACKWARD" else 1
        # Row k is the next point of this direction, or a stray table: skip it.
        have = sum(1 for p in points(key) if p and numeric(p[0])*sign > 0)
        if numeric(k) != have:
            return
        write(path, decimal(sign*(numeric(k) + 1)) + b" " + energy + b"\n", "ab")
    else:
        return
    pts = points(key)
    if not os.path.exists(os.path.join(key, "orcaIrcFrames")):
        pts.sort(key=lambda p: numeric(p[0]) if p else 0)
    if pts:
        vectors(b"IRC", pts)


def orca_irctrj(key, runtype, data):
    if not search(r"IRC", runtype, re.I):
        return
    source = lines(data)
    if not source:
        return
    m = search(rb"^#ECCE-FOLLOW (\S+) (\d+)\s*$", source[0])
    if not m:
        return
    file, off = m.groups()
    off = numeric(off, True)
    text = b"".join(source[1:]).replace(b"\r\n", b"\n")
    tag = re.sub(rb"[^\w.-]", b"_", file, flags=re.ASCII)
    state = os.path.join(key, "orcaIrcTrj." + tag.decode("ascii"))
    done, pend = 0, b""
    m = search(rb"\A(\d+)\n(.*)\Z", read(state), re.S)
    if m:
        done, pend = numeric(m.group(1), True), m.group(2)
    have = done + len(pend)
    if off <= have:
        if off + len(text) > have:
            pend += text[have - off:]
    else:
        done, pend = off, text  # bytes lost in between: start over here
    direction = b"B" if search(rb"_IRC_B_trj", file) else b"F"
    frames = []
    while True:
        ls = lines(pend)
        # A final empty field lets a rejected complete row advance the offset.
        if pend.endswith(b"\n"):
            ls.append(b"")
        if len(ls) < 2:
            break
        m = search(rb"^\s*(\d+)\s*$", ls[0])
        raw_n = m.group(1) if m else b""
        if not raw_n or raw_n == b"0" or not search(rb"^Coordinates", ls[1]):
            length = len(ls[0])  # not a frame start: resynchronise
            done += length
            pend = pend[length:]
            continue
        n = numeric(raw_n, True)
        fs = lines(pend)
        if len(fs) < n + 2 or not fs[n + 1].endswith(b"\n"):
            break
        length = sum(len(v) for v in fs[:n + 2])
        em = search(rb"\sE\s+(-?\d+\.\d+)", fs[1])
        coords = [search(rb"^\s*\S+\s+(\S+)\s+(\S+)\s+(\S+)", ln) for ln in fs[2:n + 2]]
        if all(coords):
            frames.append(([b" " + b" ".join(c.groups()) for c in coords], em.group(1) if em else b""))
        done += length
        pend = pend[length:]
    if write(state + ".new", str(done).encode("ascii") + b"\n" + pend):
        try:
            os.replace(state + ".new", state)
        except OSError:
            pass
    if not frames:
        return
    log = os.path.join(key, "orcaIrcFrames")
    if not os.path.exists(log):
        ts = []
        for line in lines(read(os.path.join(key, "orcaIrcXyz"))):
            m = search(rb"^\s*\S+\s+(\S+)\s+(\S+)\s+(\S+)", line)
            if m:
                ts.append(b" " + b" ".join(m.groups()))
        if ts:
            frame(b"IRCGEOM", ts)
        write(log, b"TS\n", "ab")
    for coord, energy in frames:
        frame(b"IRCGEOM", coord)
        write(log, direction + b" " + energy + b"\n", "ab")
    # The points so far, in the order orca.ircpoint received them (run order).
    pts = [words(line) for line in lines(read(os.path.join(key, "orcaIrcPoints"))) if words(line)]
    if pts:
        vectors(b"IRC", pts)
