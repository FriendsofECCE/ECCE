#!/usr/bin/env python3
"""ECCE-SE conformer search of a ring (#1587): methylcyclohexane has two chairs.

    ring_conformer_test.py ecce-se
Started from the equatorial chair, the search must also find the axial one,
a few kJ/mol higher. Axial or equatorial is read from the geometry: the angle
between the ring-methyl bond and the normal of the ring's mean plane.
"""
import math
import re
import subprocess
import sys
import tempfile
from pathlib import Path

failed = 0


def check(ok, what, detail=''):
    global failed
    failed += not ok
    print('ok  ' if ok else 'FAIL', what, '' if ok else detail)


def sub(a, b):
    return [x - y for x, y in zip(a, b)]


def unit(v):
    n = math.sqrt(sum(x * x for x in v))
    return [x / n for x in v]


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


# An ideal chair: ring atoms 1-6, the methyl carbon 7 equatorial on atom 1.
RHO, DZ, TILT = 1.44, 0.25, math.radians(19.5)
ATOMS = []
for i in range(6):
    a = math.radians(60 * i)
    ATOMS.append(('C', RHO * math.cos(a), RHO * math.sin(a), DZ if i % 2 == 0 else -DZ))


def substituent(i, length, axial):
    a = math.radians(60 * i)
    up = 1 if i % 2 == 0 else -1
    if axial:
        d = [0, 0, up]
    else:
        d = [math.cos(a) * math.cos(TILT), math.sin(a) * math.cos(TILT), -up * math.sin(TILT)]
    c = ATOMS[i][1:]
    return [c[k] + length * d[k] for k in range(3)]


methyl = ('C',) + tuple(substituent(0, 1.53, False))
hydrogens = []
for i in range(6):
    if i:
        hydrogens.append(('H',) + tuple(substituent(i, 1.09, True)))
        hydrogens.append(('H',) + tuple(substituent(i, 1.09, False)))
hydrogens.insert(0, ('H',) + tuple(substituent(0, 1.09, True)))
for k in range(3):  # methyl hydrogens, staggered about the C-C bond
    c = methyl[1:]
    axis = unit(sub(c, ATOMS[0][1:]))
    ref = unit(cross(axis, [0, 0, 1]))
    other = cross(axis, ref)
    phi = math.radians(120 * k + 60)
    d = [0.334 * axis[j] + 0.943 * (math.cos(phi) * ref[j] + math.sin(phi) * other[j]) for j in range(3)]
    hydrogens.append(('H',) + tuple(c[j] + 1.09 * d[j] for j in range(3)))
GEOMETRY = ATOMS + [methyl] + hydrogens


def conformer_atoms(text, rank):
    block = re.search(r'^begin conformer %d .*\n([\s\S]*?)^end conformer' % rank, text, re.M)
    return [[float(x) for x in r[2:5]] for r in (l.split() for l in block.group(1).splitlines())]


def methyl_angle(xyz):
    """Degrees between the bond ring C1-methyl C and the ring's mean-plane normal, 0 to 90."""
    # Ring bonds come from the input order: atoms 1-6 are the ring, 7 the methyl carbon, 1 bears it.
    ring = xyz[:6]
    centre = [sum(p[k] for p in ring) / 6 for k in range(3)]
    # Normal: the smallest-variance direction, by the cross product of the two diagonals of alternate atoms.
    n = unit(cross(sub(ring[2], ring[0]), sub(ring[4], ring[2])))
    n2 = unit(cross(sub(ring[3], ring[1]), sub(ring[5], ring[3])))
    normal = unit([n[k] + (n2[k] if sum(n[j] * n2[j] for j in range(3)) > 0 else -n2[k]) for k in range(3)])
    bond = unit(sub(xyz[6], ring[0]))
    return math.degrees(math.acos(min(1, abs(sum(bond[k] * normal[k] for k in range(3))))))


with tempfile.TemporaryDirectory(prefix='eccese_ring_') as work:
    rows = '\n'.join('%s %.5f %.5f %.5f' % a for a in GEOMETRY)
    Path(work, 'mch.sein').write_text('runtype conformers\nconf_window 25\ngeometry\n%s\nend\n' % rows)
    done = subprocess.run([sys.argv[1], 'mch.sein'], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    text = done.stdout.decode().replace('\r\n', '\n')
    check(done.returncode == 0, 'it runs', text[-300:])
    if done.returncode:
        sys.exit(1)
    table = re.findall(r'^(\d+) -\S+ (\S+) \S+ \d \S+$', text, re.M)
    relative = [float(x[1]) for x in table]
    print('relative energies (kJ/mol):', relative)
    angles = [methyl_angle(conformer_atoms(text, k + 1)) for k in range(len(relative))]
    print('methyl angle to the ring normal (degrees):', ['%.0f' % a for a in angles])
    equatorial = [k for k, a in enumerate(angles) if a > 55]
    axial = [k for k, a in enumerate(angles) if a < 35]
    check(len(equatorial) >= 1 and len(axial) >= 1, 'an equatorial and an axial chair are found', angles)
    if equatorial and axial:
        check(equatorial[0] == 0, 'the equatorial chair is the lowest', relative)
        gap = relative[axial[0]] - relative[equatorial[0]]
        check(3 <= gap <= 12, 'the axial chair is 3 to 12 kJ/mol higher', gap)
sys.exit(1 if failed else 0)
