#!/usr/bin/env python3
"""Atom types, charges and GROMACS files of minerals (MINFF, ClayFF), for
minff_topology.py: read a cell, repeat it, substitute atoms, assign types and
charges, write .itp and .gro.  Python's standard library only (.cif: gemmi).

Derived from atomipy 1.1 (https://pypi.org/project/atomipy/1.1/).
The parts ECCE uses were rewritten without numpy; types, charges and files are
the same as atomipy's, also where atomipy is at fault: see
docs/claude/codereg/ecce-minerals-replaces-atomipy-1167.md before "correcting"
something here.  tests/minff/minerals_test.py compares the two.

atomipy's licence:

MIT License

Copyright (c) 2024-2026 Michael Holmboe

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
"""
import ctypes
import math
import os
import re
from datetime import datetime

from ecce_qsar_chemo import RandomOrder

ATOMIPY_VERSION = "1.1"

_TWO_LETTER_ELEMENTS = frozenset(
    "li be ne na mg al si cl ar ca ti cr mn fe co ni cu zn ga ge as se br kr rb sr zr "
    "nb mo tc ru rh pd ag cd in sn sb te xe cs ba la ce pr nd pm sm eu gd tb dy er tm yb "
    "lu hf ta re os ir pt au hg tl pb bi po rn fr ra ac th pa np pu am cm bk cf es fm md "
    "no lr".split())
_ION_CHARGE = {"LI": 1.0, "NA": 1.0, "K": 1.0, "RB": 1.0, "CS": 1.0,
               "F": -1.0, "CL": -1.0, "BR": -1.0, "I": -1.0,
               "MG": 2.0, "CA": 2.0, "SR": 2.0, "BA": 2.0, "ZN": 2.0, "AL": 3.0, "FE": 3.0}
_SIGNED_ION = re.compile(r"^([A-Za-z]{1,2})(\d?)([+-])$")
_WATER_RESNAMES = frozenset("SOL HOH WAT H2O TIP TIP3 TIP4 TIP5 TIP3P TIP4P TIP5P "
                            "SPC SPCE OPC OPC3".split())
_ION_ELEMENTS = frozenset("Na K Li Cs Rb Cl F Br I Ca Mg Sr Ba Zn".split())
_ION_RESNAMES = frozenset("ION NA CL K LI CS RB F BR I CA MG ZN NA+ CL- K+ CA2+ MG2+ ZN2+ "
                          "SOD POT CLA CAL".split())
_ION_TYPE = {"Na": "Na+", "NA": "Na+", "SOD": "Na+", "Cl": "Cl-", "CL": "Cl-", "CLA": "Cl-",
             "K": "K+", "POT": "K+", "Li": "Li+", "LI": "Li+", "Cs": "Cs+", "CS": "Cs+",
             "Rb": "Rb+", "RB": "Rb+", "F": "F-", "Br": "Br-", "BR": "Br-", "I": "I-",
             "Ca": "Ca2+", "CA": "Ca2+", "CAL": "Ca2+", "Mg": "Mg2+", "MG": "Mg2+"}

# The type of an oxygen from the elements around it, sorted and joined
_OXYGEN = {}
for _type, _surroundings in (
    ("Ob", "AlAlAl AlAlAlAl AlAlFe AlAlFeo AlAleSi AleSi CaCaCaCaCaCa CaoCaoCaoCaoCaoCao "
     "FeFe FeoFeo FeFeFe FeoFeoFeo FeFeFet FeoFeoFet FeFeFeFe FeoFeoFeoFeo "
     "MgMgMgMgMgMg MghMghMghMghMghMgh MgoMgoMgoMgoMgoMgo SiSi SiSiSi TiTiTi "
     "TioTioTio"),
    ("Obt", "AlAlAlAlt FeFeFeFet FeoFeoFeoFet"),
    ("Oh", "AlAlAlH AlAlH AlAleH AleH AlFeH AlFeoH AltH CaCaCaH CahCahCahH CaoCaoCaoH "
     "FeFeFeH FeoFeoFeoH FeFeH FeoFeoH FeH FeoH FetFet FetFetH FetH HMgMgMg "
     "HMghMghMgh"),
    ("Ops", "AlAlAlt AlAlt AlAltH AlFeFe AlFeoFeo AltFeFe AltFeoFeo AlFeFet AlFeoFet "
     "AlAltFe AlAltFeo AlFet AlAlFet AltMgoMgoMgo"),
    ("Op", "AlAlSi AlFeSi AlFeoSi Fe2Fe2Fe2Fe2Fe2Fe2 FeFeFeFeFeFe FeFeSi FeoFeoSi MgMgMgSi "
     "MghMghMghSi MgoMgoMgoSi"),
    ("Oz", "AlAlSiSi"),
    ("Oalh", "AlH"),
    ("Oalhh", "AlHH"),
    ("Oahs", "AlHSi"),
    ("Omg", "AlMgSi AlMgoSi FeMgSi MgSi"),
    ("Odsub", "AlOmg MgMgSi MgoMgoSi"),
    ("Obs", "AltSi"),
    ("Oalt", "FeSi FeoSi FetSi"),
    ("Ohli", "HLiMgMg HLiMgoMgo HLioMghMgh"),
    ("Omhh", "HHMg HHMgh"),
    ("Ome", "HMg HMgh"),
    ("Ohmg", "HMgMg HMghMgh"),
    ("Osih", "HSi"),
    ("Oli", "LiMgMgSi LioMgMgSi LioMgoMgoSi"),
):
    _OXYGEN.update((_s, _type) for _s in _surroundings.split())
_OXYGEN_PREFIX = (
    ("AlHMg", "Ohmg"),
    ("AltMgh", "Ops"),
    ("FeHMg", "Ohmg"),
    ("FeoHMg", "Ohmg"),
    ("FeMgoSi", "Omg"),
    ("FeoMgSi", "Omg"),
    ("HHMgo", "Omhh"),
    ("LiLiLiLi", "Oli"),
)

_MASS = dict(zip(*[iter("""
H 1.00784 Hw 1.00784 Li 6.941 Na 22.9898 K 39.102 Rb 85.4678 Cs 132.9054 Fr 223.0197
Be 9.0122 Mg 24.305 Ca 40.078 Sr 87.62 Ba 137.327 Ra 226.0254 Sc 44.9559 Ti 47.867 V
50.9415 Cr 51.9961 Mn 54.938 Fe 55.845 Co 58.9332 Ni 58.6934 Cu 63.546 Zn 65.38 Y
88.9059 Zr 91.224 Nb 92.9064 Mo 95.95 Tc 98.0 Ru 101.07 Rh 102.9055 Pd 106.42 Ag
107.8682 Cd 112.411 Hf 178.49 Ta 180.9479 W 183.84 Re 186.207 Os 190.23 Ir 192.217
Pt 195.084 Au 196.9665 Hg 200.59 Al 26.982 Ga 69.723 In 114.818 Sn 118.71 Tl
204.3833 Pb 207.2 Bi 208.9804 B 10.811 Si 28.085 Ge 72.64 As 74.9216 Sb 121.76 Te
127.6 Po 209.0 C 12.0107 N 14.0067 O 15.9994 Ow 15.9994 F 18.9984 P 30.9738 S 32.065
Cl 35.453 Se 78.96 Br 79.904 I 126.9045 At 210.0 He 4.0026 Ne 20.1797 Ar 39.948 Kr
83.798 Xe 131.293 Rn 222.0
""".split())] * 2))
_MASS = {k: float(v) for k, v in _MASS.items()}


# ------------------------------------------------------------- arithmetic
# atomipy takes distances and angles in single precision.  An O-M-O angle near
# 180 degrees shows it in the printed digits, so the rounding is repeated here.

def _f32(x):
    return ctypes.c_float(x).value


def _round(x, digits):
    """numpy's round(): scale, round, scale back (Python's looks at the exact value)."""
    s = 10.0 ** digits
    return round(x * s) / s


def _sum(v, lo=0, n=None):
    """numpy's pairwise sum, so that a mean is the same to the last bit: whether an
    atom counts as above, below or at the middle of its layer depends on it."""
    if n is None:
        n = len(v)
    if n < 8:
        t = 0.0
        for k in range(lo, lo + n):
            t += v[k]
        return t
    if n <= 128:
        r = list(v[lo:lo + 8])
        full = n - n % 8
        for k in range(8, full, 8):
            for m in range(8):
                r[m] += v[lo + k + m]
        t = ((r[0] + r[1]) + (r[2] + r[3])) + ((r[4] + r[5]) + (r[6] + r[7]))
        for k in range(full, n):
            t += v[lo + k]
        return t
    half = n // 2
    half -= half % 8
    return _sum(v, lo, half) + _sum(v, lo + half, n - half)


def _mean(v):
    return _sum(v) / len(v)


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _norm(a):
    return math.sqrt(_dot(a, a))


# -------------------------------------------------------------- unit cells
# A box is [a, b, c, alpha, beta, gamma], [lx, ly, lz], or the nine numbers of
# a .gro (lx ly lz 0 0 xy 0 xz yz).

def _deg_acos(x):
    return math.degrees(math.acos(max(-1.0, min(1.0, x))))


def box_to_cell(box):
    box = [float(v) for v in box]
    if len(box) == 3:
        return box + [90.0, 90.0, 90.0]
    if len(box) == 6:
        return box
    if len(box) != 9:
        raise ValueError("the box has %d numbers, not 3, 6 or 9" % len(box))
    lx, ly, lz, xy, xz, yz = box[0], box[1], box[2], box[5], box[7], box[8]
    b = math.sqrt(ly ** 2 + xy ** 2)
    c = math.sqrt(lz ** 2 + xz ** 2 + yz ** 2)
    return [lx, b, c, _deg_acos((ly * yz + xy * xz) / (b * c)), _deg_acos(xz / c),
            _deg_acos(xy / b)]


def cell_to_box(cell):
    a, b, c, alpha, beta, gamma = cell
    if all(abs(v - 90.0) <= 1e-8 + 1e-5 * 90.0 for v in (alpha, beta, gamma)):
        return [a, b, c]
    xy = b * math.cos(math.radians(gamma))
    ly = math.sqrt(b ** 2 - xy ** 2)
    xz = c * math.cos(math.radians(beta))
    yz = (b * c * math.cos(math.radians(alpha)) - xy * xz) / ly
    return [a, ly, math.sqrt(c ** 2 - xz ** 2 - yz ** 2), 0.0, 0.0, xy, 0.0, xz, yz]


def _normalize(box):
    """(box of 3 or 9 numbers, cell of 6)"""
    box = [float(v) for v in box]
    if len(box) == 6:
        return cell_to_box(box), box
    return box, box_to_cell(box)


# ----------------------------------------------------------------- elements

_ELEMENT_PREFIX = (
    ("si", "Si"), ("sc", "Si"), ("al", "Al"), ("mg", "Mg"), ("ca", "Ca"), ("fe", "Fe"),
    (None, None),       # here the two-letter elements are looked up
    ("f", "F"), ("li", "Li"), ("ow", "Ow"), ("hw", "Hw"),
    ("nc", "N"), ("wat", "O"),
    ("o", "O"), ("h", "H"), ("ti", "Ti"), ("sod", "Na"), ("pot", "K"), ("cal", "Ca"),
    ("cla", "Cl"), ("oh2", "Ow"), ("na", "Na"), ("k", "K"), ("cl", "Cl"))


def set_elements(atoms):
    """Guess each atom's element from its type; the type becomes the element."""
    for atom in atoms:
        known = atom.get("element")
        if isinstance(known, str) and known.strip() and known.strip().upper() != "X":
            atom["element"] = known.strip().capitalize()
        else:
            name = (atom.get("type") or "").strip() or (atom.get("resname") or "").strip()
            low = name.lower()
            for prefix, el in _ELEMENT_PREFIX:
                if prefix is None:
                    if low in _TWO_LETTER_ELEMENTS:
                        atom["element"] = low.capitalize()
                        break
                elif low.startswith(prefix):
                    atom["element"] = el
                    break
            else:
                atom["element"] = name
        atom["type"] = atom["element"]


def set_masses(atoms):
    for atom in atoms:
        el = re.sub("[^a-zA-Z]", "", atom.get("element", ""))
        el = el[0].upper() + el[1] if len(el) > 1 and el[1].islower() else el[:1].upper()
        if el not in _MASS:
            el = el[:1]
        if el not in _MASS:
            print("Warning: unknown element '%s' (atom %s): mass 1.0 used"
                  % (atom.get("element"), atom.get("index", "?")))
        atom["mass"] = _MASS.get(el, 1.0)


# ------------------------------------------------------------------ reading

def _keep_names(atoms):
    """Elements from the names; the names stay as types."""
    names = [a["type"] for a in atoms]
    set_elements(atoms)
    for a, name in zip(atoms, names):
        a["type"] = name or a["type"]


def _number(text, kind, default):
    try:
        return kind(text)
    except ValueError:
        return default


def _read_pdb(path):
    atoms, cell, molid_in_segid = [], None, False
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if line.startswith("REMARK") and "ATOMIPY molid stored in segID" in line:
                molid_in_segid = True
            elif line.startswith("CRYST1"):
                cell = [float(line[a:b]) for a, b in
                        ((6, 15), (15, 24), (24, 33), (33, 40), (40, 47), (47, 54))]
            elif line.startswith(("ATOM", "HETATM")):
                name = line[12:16].strip()
                molid = _number(line[72:76], int, None) if molid_in_segid and len(line) >= 76 else None
                if molid is None:
                    molid = _number(line[22:26], int, 1)
                try:
                    atoms.append({"index": int(line[6:11]), "molid": molid,
                                  "resname": line[17:20].strip(), "type": name, "fftype": name,
                                  "x": float(line[30:38]), "y": float(line[38:46]),
                                  "z": float(line[46:54]),
                                  "element": line[76:78].strip().upper() if len(line) >= 78 else ""})
                except ValueError:
                    continue
    _keep_names(atoms)
    return atoms, cell


def _read_gro(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        lines = f.readlines()
    n, atoms = int(lines[1]), []
    for line in lines[2:2 + n]:
        name = line[10:15].strip()
        try:
            atom = {"molid": int(line[0:5]), "index": int(line[15:20]),
                    "resname": line[5:10].strip(), "type": name, "fftype": name, "element": None,
                    "x": float(line[20:28]) * 10.0, "y": float(line[28:36]) * 10.0,
                    "z": float(line[36:44]) * 10.0}
        except ValueError:
            continue
        if len(line) >= 68:
            try:
                atom.update(vx=float(line[44:52]) * 10.0, vy=float(line[52:60]) * 10.0,
                            vz=float(line[60:68]) * 10.0)
            except ValueError:
                pass
        atoms.append(atom)
    try:
        box = [float(v) * 10.0 for v in lines[2 + n].split()]
    except ValueError:
        box = None
    _keep_names(atoms)
    return atoms, box or None


def _read_xyz(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        lines = f.readlines()
    n, box, atoms = int(lines[0]), None, []
    comment = lines[1].strip()
    if comment.startswith("#"):
        try:
            box = [float(v) for v in comment.split("#")[1].split()]
        except ValueError:
            box = None
    for i, line in enumerate(lines[2:2 + n], 1):
        p = line.split()
        try:
            atoms.append({"molid": 1, "index": i, "resname": "UNK", "type": p[0], "fftype": p[0],
                          "element": None, "x": float(p[1]), "y": float(p[2]), "z": float(p[3])})
        except (ValueError, IndexError):
            continue
    set_elements(atoms)
    if box and len(box) == 6:
        box = cell_to_box(box)
    return atoms, box_to_cell(box) if box and len(box) in (3, 9) else None


def _one_of_each_tag(text):
    """The text without repeated single tags, which gemmi refuses."""
    seen, out, loop = set(), [], False
    for line in text.split("\n"):
        words = line.split()
        if words and words[0].lower() == "loop_" and len(words) == 1:
            loop = True
        elif words and words[0].startswith("_") and not (len(words) == 1 and loop):
            loop = False
            if words[0] in seen:
                continue
            seen.add(words[0])
        out.append(line)
    return "\n".join(out)


def _read_cif(path):
    try:
        import gemmi
    except ImportError:
        raise ValueError("reading a .cif needs gemmi (python3-gemmi); a .pdb or .gro does not")
    atoms = []
    try:
        st = gemmi.read_structure(path)
        if len(st) > 0 and len(st[0]) > 0:
            for chain in st[0]:
                for residue in chain:
                    for a in residue:
                        name = a.name.strip()
                        atoms.append({"index": len(atoms) + 1, "resname": residue.name.strip(),
                                      "molid": int(residue.seqid.num) if residue.seqid.num else 1,
                                      "type": name, "fftype": name, "element": a.element.name,
                                      "x": a.pos.x, "y": a.pos.y, "z": a.pos.z})
            set_elements(atoms)
            c = st.cell
            return atoms, [c.a, c.b, c.c, c.alpha, c.beta, c.gamma]
    except Exception:      # a crystal's .cif, not a macromolecule's
        atoms = []
    try:
        doc = gemmi.cif.read_file(path)
    except (RuntimeError, ValueError) as e:
        if "duplicate tag" not in str(e).lower():
            raise
        with open(path, encoding="utf-8", errors="replace") as f:
            doc = gemmi.cif.read_string(_one_of_each_tag(f.read()))
    small = gemmi.make_small_structure_from_block(doc.sole_block())
    for site in small.sites:
        if site.element.name in ("X", ""):
            letters = "".join(ch for ch in site.label if ch.isalpha())
            if len(letters) >= 2:
                guess = gemmi.Element(letters[:2].capitalize())
                if guess.name not in ("X", ""):
                    site.element = guess
    c = small.cell
    for i, site in enumerate(small.get_all_unit_cell_sites(), 1):
        p = c.orthogonalize(gemmi.Fractional(site.fract.x, site.fract.y, site.fract.z))
        name = site.label or site.element.name or "X"
        atoms.append({"index": i, "molid": 1, "resname": "MIN", "type": name, "fftype": name,
                      "element": site.element.name, "x": p.x, "y": p.y, "z": p.z})
    set_elements(atoms)
    return atoms, [c.a, c.b, c.c, c.alpha, c.beta, c.gamma]


def import_structure(path):
    """(atoms, box) of a .pdb, .gro, .cif or .xyz."""
    ext = os.path.splitext(path)[1].lower()
    reader = {".pdb": _read_pdb, ".gro": _read_gro, ".xyz": _read_xyz, ".cif": _read_cif,
              ".mmcif": _read_cif, ".mcif": _read_cif}.get(ext)
    if reader is None:
        with open(path, encoding="utf-8", errors="replace") as f:
            first = f.readline().strip()
        if first.startswith("REMARK") or "PDB" in first:
            reader = _read_pdb
        else:
            reader = _read_xyz if _number(first, int, None) is not None else _read_gro
    try:
        atoms, box = reader(path)
    except (ValueError, IndexError) as e:
        raise ValueError("cannot read %s: %s" % (path, e))
    if atoms and (box is None or len(box) not in (3, 6, 9)):
        raise ValueError("%s has no unit cell (CRYST1 line, box line)" % path)
    return atoms, box


# --------------------------------------------------------------- supercell

def replicate(atoms, box, times):
    """The cell repeated na x nb x nc times: (atoms, box)."""
    cell = box_to_cell(box)
    a, b, c, alpha, beta, gamma = cell
    ca, cb, cg = (math.cos(math.radians(v)) for v in (alpha, beta, gamma))
    sg = math.sin(math.radians(gamma))
    w = (ca - cb * cg) / sg
    v1 = (a, 0.0, 0.0)
    v2 = (b * cg, b * sg, 0.0)
    v3 = (c * cb, c * (ca - cb * cg) / sg, c * math.sqrt(1 - cb ** 2 - w ** 2))
    det = _dot(v1, _cross(v2, v3))
    inverse = [[x / det for x in _cross(p, q)] for p, q in ((v2, v3), (v3, v1), (v1, v2))]
    copies = []
    for atom in atoms:
        p = (atom["x"], atom["y"], atom["z"])
        copies.append((atom, [_round(_dot(row, p), 6) for row in inverse]))
    na, nb, nc = times
    A, B, C = a * na, b * nb, c * nc
    v = math.sqrt(1 - ca ** 2 - cb ** 2 - cg ** 2 + 2 * ca * cb * cg)
    rows = ((A, B * cg, C * cb), (0.0, B * sg, C * (ca - cb * cg) / sg), (0.0, 0.0, C * v / sg))
    out = []
    for k in range(nc):
        for j in range(nb):
            for i in range(na):
                for atom, f in copies:
                    g = ((f[0] + i) / na, (f[1] + j) / nb, (f[2] + k) / nc)
                    new = dict(atom, index=len(out) + 1)
                    new["x"], new["y"], new["z"] = (_round(_dot(row, g), 4) for row in rows)
                    out.append(new)
    return out, [round(v, 5) for v in cell_to_box([A, B, C, alpha, beta, gamma])]


# -------------------------------------------------------------- neighbours

def _is_h(atom):
    return atom["type"][:1].upper() == "H"


def neighbours(atoms, box, cutoff, cutoff_h=None):
    """Pairs (i, j, distance, dx, dy, dz), i < j, with periodic images; in small
    cells a pair can occur more than once, through different images.

    The order is atomipy's: sums over an atom's neighbours are taken in it."""
    if cutoff_h is None:
        cutoff_h = cutoff
    reach = max(cutoff, cutoff_h)
    box, cell = _normalize(box)
    lx, ly, lz = box[:3]
    xy, xz, yz = (box[5], box[7], box[8]) if len(box) == 9 else (0.0, 0.0, 0.0)
    # Rows of the inverse of the lattice vectors, by which atomipy counts images
    # (in a skewed cell these are not the reciprocal vectors; kept as it is).
    widths = [1.0 / _norm(row) for row in
              ((1 / lx, 0.0, 0.0), (-xy / (lx * ly), 1 / ly, 0.0),
               ((xy * yz - xz * ly) / (lx * ly * lz), -yz / (ly * lz), 1 / lz))]
    skewed = any(abs(v) > 1e-6 for v in (xy, xz, yz))
    if len(atoms) < 3000 and not skewed and min(widths) >= 2 * reach:
        return _nearest_images(atoms, box, cell, widths, cutoff, cutoff_h)
    return list(_cell_search(atoms, cell, widths, cutoff, cutoff_h, 0.0))


def _nearest_images(atoms, box, cell, widths, cutoff, cutoff_h):
    """atomipy's full distance matrix (one image per pair, sorted), but only for
    the pairs the cell search finds."""
    f = _f32
    pairs = {(p[0], p[1]) for p in _cell_search(atoms, cell, widths, cutoff, cutoff_h, 1e-3)}
    x = [(f(a["x"]), f(a["y"]), f(a["z"])) for a in atoms]
    out = []
    for i, j in sorted(pairs):
        d = []
        for k in range(3):
            r = f(x[i][k] - x[j][k])
            if r > box[k] / 2:
                r = f(r - box[k])
            if r < -box[k] / 2:
                r = f(r + box[k])
            d.append(r)
        r = f(math.sqrt(f(f(f(d[0] * d[0]) + f(d[1] * d[1])) + f(d[2] * d[2]))))
        if 1e-7 < r <= (cutoff_h if _is_h(atoms[i]) or _is_h(atoms[j]) else cutoff):
            out.append((i, j, r, -d[0], -d[1], -d[2]))
    return out


def _cell_search(atoms, cell, widths, cutoff, cutoff_h, margin):
    f = _f32
    a, b, c, alpha, beta, gamma = cell
    ca, cb, cg = (math.cos(math.radians(v)) for v in (alpha, beta, gamma))
    sg = math.sin(math.radians(gamma))
    cx, cy = c * cb, c * (ca - cb * cg) / sg
    h00, h01, h02, h11, h12, h22 = map(f, (
        a, b * cg, cx, b * sg, cy, math.sqrt(max(0.0, c ** 2 - cx ** 2 - cy ** 2))))
    i00, i11, i22 = f(1 / h00), f(1 / h11), f(1 / h22)
    i01, i12 = f(-h01 / (h00 * h11)), f(-h12 / (h11 * h22))
    i02 = f((h01 * h12 - h02 * h11) / (h00 * h11 * h22))
    v1, v2, v3 = (h00, 0.0, 0.0), (h01, h11, 0.0), (h02, h12, h22)
    volume = abs(_dot(v1, _cross(v2, v3)))
    reach = max(cutoff, cutoff_h)
    n = [max(1, int(volume / _norm(_cross(p, q)) / (reach + margin)))
         for p, q in ((v2, v3), (v3, v1), (v1, v2))]
    pos, hydrogen, cells = [], [_is_h(atom) for atom in atoms], {}
    for i, atom in enumerate(atoms):
        x, y, z = f(atom["x"]), f(atom["y"]), f(atom["z"])
        u, v, w = (f(f(t) % 1.0) for t in (i00 * x + i01 * y + i02 * z, i11 * y + i12 * z, i22 * z))
        pos.append((f(h00 * u + h01 * v + h02 * w), f(h11 * v + h12 * w), f(h22 * w)))
        key = tuple(min(int(t * m), m - 1) for t, m in zip((u, v, w), n))
        cells.setdefault(key, []).append(i)
    for members in cells.values():
        members.reverse()
    images = [range(-m, m + 1) for m in
              (max(1, math.ceil((reach + margin) / t)) for t in widths)]
    offsets = [(i, j, k) for k in images[2] for i in images[0] for j in images[1]]
    n0, n1, n2 = n
    shifts = {}
    for key in sorted(cells):
        here = [(i, hydrogen[i]) + pos[i] for i in cells[key]]
        for o in offsets:
            p, q, r = key[0] + o[0], key[1] + o[1], key[2] + o[2]
            there = cells.get((p % n0, q % n1, r % n2))
            if there is None:
                continue
            s = (p // n0, q // n1, r // n2)
            if s not in shifts:
                shifts[s] = (f(h00 * s[0] + h01 * s[1] + h02 * s[2]),
                             f(h11 * s[1] + h12 * s[2]), f(h22 * s[2]))
            sx, sy, sz = shifts[s]
            for i, h, xi, yi, zi in here:
                for j in there:
                    if i >= j:
                        continue
                    xj, yj, zj = pos[j]
                    limit = (cutoff_h if h or hydrogen[j] else cutoff) + margin
                    dx, dy, dz = xj - xi + sx, yj - yi + sy, zj - zi + sz
                    if dx * dx + dy * dy + dz * dz > (limit + 1e-3) ** 2:
                        continue
                    dx, dy, dz = f(f(xj - xi) + sx), f(f(yj - yi) + sy), f(f(zj - zi) + sz)
                    d = f(math.sqrt(f(f(f(dx * dx) + f(dy * dy)) + f(dz * dz))))
                    if 1e-7 < d <= limit:
                        yield i, j, d, dx, dy, dz


def bonds_and_angles(atoms, box, cutoff_h=1.2, cutoff=2.45, same_molecule=True, angles=True):
    """Sets each atom's "neigh" and "bonds"; returns the bonds (i, j, distance)
    and angles (i, centre, k, degrees), sorted."""
    f = _f32
    for atom in atoms:
        atom["neigh"], atom["bonds"] = [], []
    bonds, vectors = [], [[] for _ in atoms]
    for i, j, d, dx, dy, dz in neighbours(atoms, box, max(cutoff, cutoff_h), cutoff_h):
        p, q = atoms[i], atoms[j]
        if p["element"] == q["element"] or (same_molecule and p["molid"] != q["molid"]):
            continue
        p["neigh"].append(j)
        p["bonds"].append((j, d))
        q["neigh"].append(i)
        q["bonds"].append((i, d))
        bonds.append((i, j, d))
        vectors[i].append((j, dx, dy, dz))
        vectors[j].append((i, -dx, -dy, -dz))
    bonds.sort(key=lambda t: t[:2])
    found = []
    to_degrees = f(180.0 / math.pi)
    for i, near in enumerate(vectors if angles else ()):
        lengths = [f(math.sqrt(f(x * x + y * y + z * z))) for _, x, y, z in near]
        for m in range(len(near)):
            j, x, y, z = near[m]
            for n in range(m + 1, len(near)):
                k, u, v, w = near[n]
                cos = f(f(x * u + y * v + z * w) / f(lengths[m] * lengths[n]))
                if cos >= 1.0:
                    angle = 0.0
                elif cos <= -1.0:
                    angle = 180.0
                else:
                    angle = f(f(math.acos(cos)) * to_degrees)
                found.append((min(j, k), i, max(j, k), angle))
    found.sort(key=lambda t: (t[1], t[0], t[2]))
    return bonds, found


# ------------------------------------------------------------ substitution

def random_order(seed=None):
    """The order in which sites are tried; a seed gives the same sites as in
    ECCE's versions with numpy."""
    return RandomOrder(int.from_bytes(os.urandom(4), "little") if seed is None else seed)


def _symmetric_along_z(z, tolerance=0.1):
    middle, groups = _mean(z), {}
    for d in sorted(abs(v - middle) for v in z):
        for key in groups:
            if abs(d - key) < tolerance:
                groups[key] += 1
                break
        else:
            groups[d] = 1
    even = sum(1 for count in groups.values() if count % 2 == 0)
    return even > len(groups) - even


def substitute(atoms, box, count, old, new, min_distance, order):
    """Turns `count` atoms of type (else element) `old` into `new`, half of them in
    each half of the layer along z, no two closer than min_distance A."""
    atoms = [dict(a) for a in atoms]
    z = [a["z"] for a in atoms]
    middle, shift = _mean(z), 0.0
    if middle > 1 or _symmetric_along_z(z):
        shift = middle
        for a in atoms:
            a["z"] += -shift
    if count > 0:
        dummy = [{"type": new}]
        set_elements(dummy)
        sites = [a for a in atoms if a["type"] in (old, new)]
        if not sites:
            set_elements(atoms)
            sites = [a for a in atoms if a["element"].upper() in (old.upper(), new.upper())]
            if not sites:
                raise ValueError("no atom of type or element '%s' or '%s' to substitute" % (old, new))
        zs = [a["z"] for a in sites]
        centre = _mean(zs)
        near = [set() for _ in sites]
        sequence = order.permutation(len(sites))
        for i, j, *_ in neighbours(sites, box, min_distance):
            near[i].add(j)
            near[j].add(i)
        taken = {i for i, a in enumerate(sites) if a["type"] == new}
        low = high = level = 0
        for i in sequence:
            if low + high + level >= count:
                break
            if sites[i]["type"] == new or near[i] & taken:
                continue
            if low < count / 2 and zs[i] < centre:
                low += 1
            elif high < count / 2 and zs[i] > centre:
                high += 1
            elif zs[i] == centre:
                level += 1
            else:
                continue
            sites[i]["type"], sites[i]["element"] = new, dummy[0]["element"]
            taken.add(i)
        for a in sites:
            a["fftype"] = a["type"]
        print("Substituted %s -> %s: %d in the lower half, %d in the upper half, %d at the centre"
              % (old, new, low, high, level))
    if abs(shift) > 0:
        for a in atoms:
            a["z"] += shift
    return atoms


# ------------------------------------------------------ atom types, charges

def _is_solvent_or_ion(atom):
    residue = (atom.get("resname") or "").strip().upper()
    if residue in _WATER_RESNAMES:
        return True
    el = str(atom.get("element") or atom.get("type") or "").strip()
    return el.capitalize() in _ION_ELEMENTS and residue in (el.upper(), "ION", "IONS")


def _ion_charge(atom):
    """The whole charge of an atom that is an ion by its label (Na+) or its
    residue; None for an atom of the mineral."""
    m = _SIGNED_ION.match(atom["type"].strip())
    if m:
        q = float(m.group(2) or 1)
        return q if m.group(3) == "+" else -q
    el = (str(atom.get("element") or "").strip() or atom["type"].strip()).upper()
    if (atom.get("resname") or "").strip().upper() in (el, "ION", "IONS"):
        return _ION_CHARGE.get(el)
    return None


_SITES_COMMON = (("si", "Si"), ("sc", "Si"), ("ale", "Ale"), ("alt", "Alt"), ("al", "Al"),
                 ("mg", "Mg"), ("ca", "Ca"))
_SITES_MINFF = _SITES_COMMON + (
    ("fee", "Fee"), ("fet", "Fet"), ("fe", "Fe"), ("f", "F"), ("li", "Li"), ("ow", "Ow"),
    ("hw", "Hw"), ("o", "O"), ("h", "H"), ("ti", "Ti"))
_SITES_CLAYFF = _SITES_COMMON + (
    ("fe", "Fe"), ("li", "Li"), ("ow", "Ow"), ("hw", "Hw"), ("o", "O"), ("h", "H"))
_SITES_WATER = (("o", "Ow"), ("h", "Hw"))
_SITES_ION = (("sod", "Na"), ("na", "Na"), ("cl", "Cl"), ("pot", "K"), ("k", "K"))


def _set_site_elements(atoms, prefixes):
    for atom in atoms:
        low, residue = atom["type"].lower(), atom.get("resname")
        table = {"SOL": _SITES_WATER, "ION": _SITES_ION}.get(residue, prefixes)
        for prefix, el in table:
            if low.startswith(prefix):
                atom["element"] = el
                break
        else:
            if table is prefixes:
                atom["element"] = atom["type"]
        atom["type"] = atom["fftype"] = atom["element"]


def _report(atom, what, around):
    print("%s (atom %s), neighbours: %s" % (what, atom.get("index", "?"), " ".join(around) or "none"))


def _mg_type(cn, count):
    if cn != 6:
        return "Mg_ov" if cn > 6 else "Mg_un"
    mg = count["Mg"]
    if mg > count["Si"]:
        return "Mgh" if mg < count["H"] else "Mgo"
    return "Mgo" if count["Al"] > mg or count["Fe"] > mg else "Mgh"


def _al_type(cn, o):
    return {6: "Alo", 5: "Ale", 4: "Alt"}.get(o) or ("Al_ov" if cn > 6 else "Al_un" if cn < 4 else None)


def _li_type(cn):
    return "Lio" if cn in (4, 6) else "Lio_ov" if cn > 6 else "Lio_un" if cn == 5 else None


def _ca_type_other(atom, cn, around):
    """Calcium with neither six nor four oxygens."""
    if around.count("F") == 8:
        return "Cah"
    _report(atom, "Ca with %d neighbours" % cn, around)
    return "Cao_ov" if cn > 6 else "Cao_un" if cn < 6 else None


def _metal_minff(atom, cn, around, count):
    kind, o = atom["type"].lower(), around.count("O")
    if kind.startswith("li"):
        return _li_type(cn)
    if kind.startswith("si"):
        return {4: "Sit", 3: "Site", 6: "Sio"}.get(o) or ("Si_ov" if cn > 4 else "Si_un" if cn < 4 else None)
    if kind.startswith("al"):
        return _al_type(cn, o)
    if kind.startswith("mg"):
        return _mg_type(cn, count)
    if kind.startswith("ti"):
        return {6: "Tio", 4: "Tit"}.get(cn) or ("Ti_ov" if cn > 6 else "Ti_un" if cn < 4 else None)
    if kind.startswith("ca"):
        if o == 6:
            ca, si = count["Ca"], count["Si"]
            if ca > si:
                return "Cah" if ca < count["H"] else "Cao"
            return "Cah" if ca < si and count["Al"] <= ca else "Cao"
        return "Cah" if o == 4 else _ca_type_other(atom, cn, around)
    if kind.startswith("fe"):
        mean = atom.get("mean_bond", 0.0)
        if o == 6:
            return "Feo3" if mean < _f32(2.07) else "Feo2"
        if o == 5:
            return "Fee3" if mean < 2.0 else "Fee2"
        if o == 4:
            return "Fet3" if mean < 2.0 else "Fet2"
        return "Fe_ov" if cn > 6 else "Fe_un" if cn < 4 else None
    if kind.startswith("f"):
        if cn not in (3, 4):
            _report(atom, "F with %d neighbours" % cn, around)
        return "Fs" if cn in (3, 4) else "Fs_ov" if cn > 4 else "Fs_un"
    return None


def _metal_clayff(atom, cn, around, count):
    el, o = atom["element"], around.count("O")
    if el == "Li":
        return _li_type(cn)
    if el == "Si":
        return "Sit" if o == 4 else "Si_ov" if cn > 4 else "Si_un" if cn < 4 else None
    if el == "Al":
        return _al_type(cn, o)
    if el == "Mg":
        return _mg_type(cn, count)
    if el == "Ca":
        return {6: "Cao", 4: "Cah"}.get(o) or _ca_type_other(atom, cn, around)
    if el.lower().startswith("fe"):
        if o == 6:
            return "Feo"
        if o == 4:
            return "Fe3t" if atom.get("mean_bond", 0.0) < 2.0 else "Fe2t"
        return "Fe_ov" if cn > 6 else "Fe_un" if cn < 4 else None
    return None


def _oxygen(atom, atoms, cn, around):
    text = "".join(around)
    if text in _OXYGEN:
        return _OXYGEN[text]
    for prefix, name in _OXYGEN_PREFIX:
        if text.startswith(prefix):
            return name
    if text == "AlSi":
        return "Oalt" if any(atoms[j]["fftype"] == "Alt" for j in atom["neigh"]) else "Oalsi"
    if text == "HH":
        return "Ow"
    if cn > 2:
        _report(atom, "O with too many neighbours", around)
        return "O_ov"
    if text == "Si":
        return "Osi"
    if text == "AlAl":
        return "Oal"
    if cn == 1 or text == "AlMg":
        _report(atom, "O with too few neighbours", around)
        return "O_un"
    return "Osi"


def _assign_types(atoms, box, prefixes, metal):
    for second in (False, True):       # the second time with Alt, Ale, Fet as neighbours
        _set_site_elements(atoms, prefixes)
        if not second:
            bonds_and_angles(atoms, box, same_molecule=False, angles=False)
            apart = {i for i, a in enumerate(atoms) if _is_solvent_or_ion(a)}
            for i, atom in enumerate(atoms):
                if apart and i not in apart:
                    atom["neigh"] = [j for j in atom["neigh"] if j not in apart]
                    atom["bonds"] = [b for b in atom["bonds"] if b[0] not in apart]
                if i not in apart and atom["neigh"] and atom["element"] == "Fe" and atom["bonds"]:
                    total = 0.0
                    for _, d in atom["bonds"]:
                        total = _f32(total + d)
                    atom["mean_bond"] = _f32(total / len(atom["bonds"]))
        count = dict.fromkeys(("H", "Mg", "Si", "Al", "Fe", "Ca"), 0)
        for atom in atoms:
            if atom["element"] in count:
                count[atom["element"]] += 1
        for atom in atoms:
            if not atom["neigh"] or _is_solvent_or_ion(atom):
                continue
            cn = len(atom["neigh"])
            around = sorted(atoms[j]["element"] for j in atom["neigh"])
            low = atom["type"].lower()
            name = metal(atom, cn, around, count)
            if name is None and (low.startswith("h") if metal is _metal_minff else atom["element"] == "H"):
                name = "H" if cn == 1 else "H_ov"
            elif name is None and (low.startswith("o") if metal is _metal_minff else atom["element"] == "O"):
                name = _oxygen(atom, atoms, cn, around)
            if name:
                atom["fftype"] = name
        for atom in atoms:
            atom["type"] = atom["fftype"]


def _valence(table, name):
    low = name.lower()
    for prefix, z in table:
        if low.startswith(prefix):
            return z
    return 0


_VALENCE_MINFF = (("si", 4), ("al", 3), ("fe2", 2), ("feo2", 2), ("fet2", 2), ("fee2", 2),
                  ("fe3", 3), ("feo3", 3), ("fet3", 3), ("fee3", 3), ("ti", 4), ("li", 1),
                  ("mg", 2), ("ca", 2), ("h", 1))
_VALENCE_CLAYFF = (("si", 4), ("al", 3), ("fe2", 2), ("fe3", 3), ("f", 3), ("ti", 4), ("li", 1),
                   ("mg", 2), ("ca", 2), ("h", 1))
_CHARGE_MINFF = {
    "Alo": 1.782, "Alt": 1.782, "Ale": 1.985, "Tio": 2.48, "Feo3": 1.5, "Fet3": 1.5, "Fee3": 1.75,
    "Feo2": 1.184, "Fet2": 1.184, "Fee2": 1.32, "Fs": -0.76, "Na": 1.0, "K": 1.0, "Cs": 1.0,
    "Mgo": 1.562, "Mgh": 1.74, "Mge": 1.635, "Cao": 1.66, "Cah": 1.52, "Ca": 2.0, "Sit": 1.884,
    "Sio": 1.884, "Site": 2.413, "Lio": 0.86, "H": 0.4, "Cl": -1.0}
_CHARGE_CLAYFF = {
    "Alo": 1.575, "Alt": 1.575, "Ale": 1.8125, "Feo": 1.575, "Fe3t": 1.575, "Mgo": 1.36,
    "Mgh": 1.05, "Cao": 1.36, "Cah": 1.05, "Sit": 2.1, "Lio": 0.86, "H": 0.425, "Na": 1.0,
    "K": 1.0, "Cs": 1.0, "Ca": 2.0, "Cl": -1.0}


def _assign_charges(atoms, table, valences, water, fluorine):
    """Cations and hydrogens from the table; an anion takes what its cations
    leave of their formal charge, shared among each cation's neighbours."""
    table = {k.lower(): q for k, q in table.items()}
    for atom in atoms:
        atom["charge"] = table.get(atom["type"].lower(), 0.0)
    anions = [("o", -2.0)] + ([("fs", -1.0)] if fluorine else [])
    for prefix, formal in anions:
        for atom in atoms:
            if atom["neigh"] and atom["type"].lower().startswith(prefix):
                left = 0.0
                for j in atom["neigh"]:
                    near = atoms[j]
                    left += (_valence(valences, near["type"]) - near["charge"]) / (len(near["neigh"]) or 1)
                atom["charge"] = formal + left
    for atom in atoms:
        if atom["type"].lower()[:2] in ("hw", "ow"):
            atom["charge"] = water[atom["type"].lower()[:2]]
    total = sum(a["charge"] for a in atoms)
    print("Total charge: %.6f" % total)
    if abs(round(total) - total) > 1e-05:
        oxygens = [a for a in atoms if a["type"].lower().startswith("o")]
        print("Warning: the total charge is not a whole number; %d oxygens take the difference to %d"
              % (len(oxygens), round(total)))
        for a in oxygens:
            a["charge"] += (round(total) - total) / len(oxygens)


def _force_field(atoms, box, sites, metal, charges, valences, water, fluorine):
    # by number, as atomipy: atoms that share a number share the charge
    ions = {a["index"]: q for a in atoms for q in [_ion_charge(a)]}
    ions = {i: q for i, q in ions.items() if q is not None}
    set_elements(atoms)
    set_masses(atoms)
    _assign_types(atoms, box, sites, metal)
    _assign_charges(atoms, charges, valences, water, fluorine)
    for a in atoms:
        a["charge"] = ions.get(a["index"], a["charge"])
    return atoms


def minff(atoms, box):
    """MINFF atom types and charges."""
    return _force_field(atoms, box, _SITES_MINFF, _metal_minff, _CHARGE_MINFF, _VALENCE_MINFF,
                        {"hw": 0.447585, "ow": -0.89517}, True)


def clayff(atoms, box):
    """ClayFF atom types (atomipy's names) and charges."""
    return _force_field(atoms, box, _SITES_CLAYFF, _metal_clayff, _CHARGE_CLAYFF, _VALENCE_CLAYFF,
                        {"hw": 0.4238, "ow": -0.8476}, False)


# ------------------------------------------------------------------ writing

def _header():
    return "Generated by ECCE (after atomipy %s) on %s" % (
        ATOMIPY_VERSION, datetime.now().strftime("%Y-%m-%d"))


def write_gro(atoms, box, path):
    box, _ = _normalize(box)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("%s\n%d\n" % (_header(), len(atoms)))
        for i, a in enumerate(atoms, 1):
            f.write("%5d%-5s%5s%5d%8.3f%8.3f%8.3f" % (
                a["molid"] % 100000, a["resname"][:5], a["type"], i % 100000,
                a["x"] * 0.1, a["y"] * 0.1, a["z"] * 0.1))
            if a.get("vx") is not None:
                f.write("%8.4f%8.4f%8.4f" % (a["vx"] * 0.1, a["vy"] * 0.1, a["vz"] * 0.1))
            f.write("\n")
        f.write("".join(" %10.5f" % (v * 0.1) for v in box) + "\n")


def _angle_term(names, degrees, k):
    """(angle, force constant): M-O-H and water from the literature, the others
    from the structure."""
    hydrogens = sum(1 for t in names if t[:1].upper() == "H")
    if hydrogens == 1:
        return 110.0, 50.208 if any(t.startswith("Mg") for t in names) else 125.52
    if hydrogens >= 2:
        return 109.47, 383.0
    return degrees, float(k)


def _count_from_one(terms):
    # atomipy shifts the numbers only if atom 0 is among the first atoms, so
    # a list without it is one off; kept, see docs/claude.
    if terms and min(t[0] for t in terms) == 0:
        return [tuple(v + 1 for v in t[:-1]) + (t[-1],) for t in terms]
    return terms


def _ion_type(atom):
    name = atom["fftype"] or atom["type"] or "X"
    if str(atom["resname"]).strip().upper() in _ION_RESNAMES or name.upper() in _ION_RESNAMES:
        return _ION_TYPE.get(name.rstrip("+-0123456789"), name)
    return name


def write_itp(atoms, box, path, molecule="MIN", angle_k=500):
    """One [ moleculetype ] of all atoms: O-H bonds, every angle, restraints."""
    bonds, angles = bonds_and_angles(atoms, box)
    bonds, angles = _count_from_one(bonds), _count_from_one(angles)
    types = [a["type"] for a in atoms]
    names = types[-1:] + types      # from 1; atom 0 only by the fault above
    bonds = [b for b in bonds if names[b[0]][:1] == "H" or names[b[1]][:1] == "H"]
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("; Gromacs topology file\n; %s\n" % _header())
        f.write("; Total charge of the system is %.6f\n" % round(sum(a["charge"] for a in atoms), 6))
        f.write("; Structure with %d atoms, %d bonds, %d angles\n\n" % (len(atoms), len(bonds), len(angles)))
        f.write("[ moleculetype ]\n; molname   nrexcl\n%s         1\n\n" % molecule[:3].upper())
        f.write("[ atoms ]\n; id   attype  resnr resname  atname   cgnr        charge      mass\n")
        for i, a in enumerate(atoms, 1):
            f.write("%-7d %-7s %-7d %-7s %-7s %-7d  %10.6f    %7.4f\n" % (
                i, _ion_type(a), a["molid"], a["resname"][:3].upper(), a["type"], i,
                round(a["charge"], 6), round(a["mass"], 6)))
        if bonds:
            f.write("\n[ bonds ]\n; i     j       funct\n")
        for i, j, d in bonds:
            f.write("%-5d %-5d 1     ; %-8.4f %s-%s\n" % (i, j, d / 10, names[i], names[j]))
        if angles:
            f.write("\n[ angles ]\n; i    j   k   type   theta   force.c.\n")
        for i, j, k, degrees in angles:
            around = (names[i], names[j], names[k])
            f.write("%-5d %-5d %-5d 1     %-6.2f   %-8.2f ; %s-%s-%s\n"
                    % ((i, j, k) + _angle_term(around, degrees, angle_k) + around))
        f.write("\n#ifdef POSRES  \n[ position_restraints ]\n; atom  type      fx      fy      fz\n")
        for i, name in enumerate(types, 1):
            if name.startswith(("Al", "Si", "Mg")):
                f.write("%-6d\t1     \t100   \t100   \t10000 \n" % i)
        f.write("#endif\n\n#ifdef POSRES_MINFF \n[ position_restraints ]\n; atom  type      fx      fy      fz\n")
        for i, name in enumerate(types, 1):
            if not name.startswith("H"):
                f.write("%-6d\t1     \t1000  \t1000  \t1000  \n" % i)
        f.write("#endif\n\n")
