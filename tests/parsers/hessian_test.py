#!/usr/bin/env python3
"""HESSIAN result (#486): each reader's numbers give the frequencies the code printed.

The Hessian is mass-weighted, translations and rotations are projected out,
and the eigenvalues are turned into wavenumbers.  Real outputs of each code.
"""
import json
import os
import re
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
PARSERS = os.path.join(HERE, "..", "..", "scripts", "parsers")
FIX = os.path.join(HERE, "fixtures")
BOHR = 0.52917721067
# sqrt(hartree / (bohr^2 amu)) in cm-1
CM1 = 5140.4871


def run(script, path, begin=None, end=None):
    """The reader's answer for the file, or for its lines from begin to end as the job monitor hands them over."""
    with open(path, "rb") as f:
        data = f.read()
    if begin:
        data = re.search(rb"^%s\b.*?^%s\n" % (begin, end), data, re.M | re.S).group(0)
    out = subprocess.run([sys.executable, os.path.join(PARSERS, script)],
                         input=data, capture_output=True, check=True).stdout.decode()
    key, size, values, units = re.fullmatch(
        r"key: (\w+)\nsize:\n(\d+)\nvalues:\n(.*)\nunits:\n(\S+)\nEND\n", out, re.S).groups()
    assert key == "HESSIAN" and units == "Hartree/Bohr**2", out[:200]
    vals = np.array(values.split(), dtype=float)
    assert len(vals) == int(size)
    return vals


def frequencies(upper, masses, coords_bohr):
    n3 = 3 * len(masses)
    assert len(upper) == n3 * (n3 + 1) // 2
    h = np.zeros((n3, n3))
    h[np.triu_indices(n3)] = upper
    h = h + h.T - np.diag(np.diag(h))
    m = np.repeat(np.asarray(masses, float), 3)
    hm = h / np.sqrt(np.outer(m, m))
    # translations and rotations as orthonormal vectors in mass-weighted space
    x = np.asarray(coords_bohr, float)
    com = (x * np.asarray(masses)[:, None]).sum(0) / sum(masses)
    x = x - com
    rows = []
    for k in range(3):
        v = np.zeros((len(masses), 3))
        v[:, k] = 1
        rows.append((v * np.sqrt(masses)[:, None]).ravel())
    for k in range(3):
        e = np.zeros(3)
        e[k] = 1
        rows.append((np.cross(e, x) * np.sqrt(masses)[:, None]).ravel())
    q, r = np.linalg.qr(np.array(rows).T)
    q = q[:, np.abs(np.diag(r)) > 1e-8]
    p = np.eye(n3) - q @ q.T
    w = np.linalg.eigvalsh(p @ hm @ p)
    nu = np.sign(w) * np.sqrt(np.abs(w)) * CM1
    return np.sort(nu)


def vibrations(nu, nvib):
    # the projector leaves zeros in place of the removed motions: drop the zeros nearest 0
    order = np.argsort(np.abs(nu))
    return np.sort(np.delete(nu, order[:len(nu) - nvib]))


def compare(label, upper, masses, coords, printed):
    printed = np.sort([p for p in printed if abs(p) > 1.0])
    got = vibrations(frequencies(upper, masses, coords), len(printed))
    worst = np.abs(got - printed).max()
    print("%-22s %2d modes, largest difference %.3f cm-1" % (label, len(printed), worst))
    assert worst < 0.5, (label, got, printed)


def orca():
    path = os.path.join(FIX, "hessian", "benzene.hess")
    upper = run("orca.hessian", path)
    atoms = []
    with open(path) as f:
        take = False
        for line in f:
            if line.startswith("$atoms"):
                take = True
                next(f)
            elif take and line.strip():
                s = line.split()
                atoms.append([float(v) for v in s[1:]])
    atoms = np.array(atoms)
    printed = json.load(open(os.path.join(FIX, "hessian", "benzene.json")))["printed_cm1"]
    compare("ORCA benzene", upper, atoms[:, 0], atoms[:, 1:], printed)


def nwchem():
    base = os.path.join(FIX, "hessian", "methane")
    upper = run("nwchem.hessian", base + ".hess")
    d = json.load(open(base + ".json"))
    xyz = np.array([a[1:] for a in d["atoms"]]) / BOHR
    compare("NWChem methane", upper, d["masses"], xyz, d["printed_cm1"])


ISOTOPE = {"H": 1.00782503, "C": 12.0, "N": 14.0030740, "O": 15.9949146}


def gaussian(log):
    path = os.path.join(FIX, "gaussian-16", log)
    upper = run("gaussian-16.hessian", path)
    text = open(path, errors="replace").read()
    arch = text[text.rfind("\n 1\\1\\"):].replace("\n ", "").replace("\n", "")
    head = arch.split("\\\\")
    # the archive's molecule block: charge,multiplicity then symbol,x,y,z (angstrom)
    rows = [r.split(",") for r in head[3].split("\\")[1:]]
    sym = [r[0] for r in rows]
    xyz = np.array([[float(v) for v in r[1:4]] for r in rows]) / BOHR
    assert xyz.shape[0] == len(sym)
    # the archive's frame is the log's last Input orientation (as the stored geometry)
    blocks = re.findall(r"Input orientation:.*?-{20,}\n.*?-{20,}\n(.*?)-{20,}", text, re.S)
    last = np.array([[float(v) for v in l.split()[3:6]] for l in blocks[-1].strip().split("\n")]) / BOHR
    assert last.shape == xyz.shape and np.allclose(last, xyz, atol=2e-5), (last, xyz)
    freqs = []
    for line in text.split("\n"):
        if line.startswith(" Frequencies --"):
            freqs += [float(v) for v in line.split("--")[1].split()]
    compare("G16 " + log, upper, [ISOTOPE[s] for s in sym], xyz, freqs)


def ecceqm():
    path = os.path.join(FIX, "ecceqm", "h2o_hessian.qmout")
    upper = run("ecceqm.parse", path, b"begin hessian", b"end hessian")
    text = open(path).read()

    def rows(name):
        body = re.search(r"^begin %s\b.*\n((?:.*\n)*?)end %s$" % (name, name), text, re.M).group(1)
        return [l.split() for l in body.splitlines()]
    atoms = rows("geometry")
    xyz = np.array([[float(v) for v in a[2:5]] for a in atoms]) / BOHR
    compare("ECCE-QM h2o", upper, [ISOTOPE[a[1]] for a in atoms], xyz,
            [float(r[1]) for r in rows("vibrations")])


def main():
    orca()
    ecceqm()
    nwchem()
    for log in sys.argv[1:] or ["h2o_freq_thermo.log", "co_freq.log", "h2o_optfreq.log"]:
        gaussian(log)
    print("hessian_test ok")


main()
