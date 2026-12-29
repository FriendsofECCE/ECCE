#!/usr/bin/env python3
"""ECCE-SE conformer search of rings (#1587): methylcyclohexane has two chairs; cyclooctane, decalin.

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



# --- Stage 2: rings of eight and more, fused rings -----------------------------------------
DECALINS = {
    'cis': [
        ('C', -0.710, 0.295, 0.719),
        ('C', -0.021, 0.921, -0.510),
        ('C', 1.447, 0.475, -0.633),
        ('C', 2.232, 0.787, 0.649),
        ('C', 1.574, 0.124, 1.867),
        ('C', 0.107, 0.558, 1.998),
        ('C', -1.013, -1.200, 0.509),
        ('C', -0.831, 0.646, -1.790),
        ('C', -1.140, -0.844, -1.991),
        ('C', -1.849, -1.424, -0.759),
        ('H', -1.700, 0.801, 0.848),
        ('H', -0.002, 2.029, -0.361),
        ('H', 1.513, -0.617, -0.841),
        ('H', 1.929, 0.994, -1.497),
        ('H', 2.272, 1.892, 0.803),
        ('H', 3.286, 0.433, 0.547),
        ('H', 1.639, -0.985, 1.772),
        ('H', 2.133, 0.397, 2.794),
        ('H', 0.083, 1.651, 2.223),
        ('H', -0.367, 0.045, 2.868),
        ('H', -0.069, -1.786, 0.428),
        ('H', -1.564, -1.602, 1.392),
        ('H', -0.289, 1.047, -2.680),
        ('H', -1.798, 1.201, -1.732),
        ('H', -1.783, -0.978, -2.894),
        ('H', -0.199, -1.409, -2.184),
        ('H', -2.034, -2.515, -0.906),
        ('H', -2.846, -0.937, -0.640),
    ],
    'trans': [
        ('C', 0.721, 0.276, 0.019),
        ('C', 1.501, -0.169, -1.230),
        ('C', 0.786, 0.268, -2.516),
        ('C', -0.650, -0.272, -2.553),
        ('C', -1.432, 0.172, -1.309),
        ('C', -0.719, -0.272, -0.020),
        ('C', 1.433, -0.167, 1.309),
        ('C', -1.501, 0.170, 1.230),
        ('C', -0.787, -0.274, 2.514),
        ('C', 0.648, 0.270, 2.555),
        ('H', 0.672, 1.392, 0.018),
        ('H', 1.610, -1.279, -1.227),
        ('H', 2.531, 0.262, -1.209),
        ('H', 0.766, 1.383, -2.570),
        ('H', 1.352, -0.093, -3.408),
        ('H', -0.627, -1.387, -2.601),
        ('H', -1.167, 0.085, -3.476),
        ('H', -1.538, 1.283, -1.316),
        ('H', -2.462, -0.257, -1.342),
        ('H', -0.671, -1.388, -0.019),
        ('H', 1.543, -1.277, 1.314),
        ('H', 2.461, 0.265, 1.345),
        ('H', -2.531, -0.261, 1.207),
        ('H', -1.610, 1.280, 1.231),
        ('H', -1.354, 0.082, 3.408),
        ('H', -0.764, -1.388, 2.563),
        ('H', 1.165, -0.089, 3.477),
        ('H', 0.623, 1.385, 2.607),
    ],
}


def dihedral(p0, p1, p2, p3):
    b0, b1, b2 = sub(p0, p1), sub(p2, p1), sub(p3, p2)
    b1 = unit(b1)
    v = [b0[k] - sum(b0[j] * b1[j] for j in range(3)) * b1[k] for k in range(3)]
    w = [b2[k] - sum(b2[j] * b1[j] for j in range(3)) * b1[k] for k in range(3)]
    x = sum(v[k] * w[k] for k in range(3))
    y = sum(cross(b1, v)[k] * w[k] for k in range(3))
    return math.degrees(math.atan2(y, x))


def crown_cyclooctane():
    """Cyclooctane as the D4d crown: ring atoms 1-8 alternately up and down, then two hydrogens on each."""
    ring = [('C', 1.45 * math.cos(math.radians(45 * i)), 1.45 * math.sin(math.radians(45 * i)),
             0.55 if i % 2 == 0 else -0.55) for i in range(8)]
    hyd = []
    for i in range(8):
        c = ring[i][1:]
        u1 = unit(sub(ring[i - 1][1:], c))
        u2 = unit(sub(ring[(i + 1) % 8][1:], c))
        bis = unit([-(u1[k] + u2[k]) for k in range(3)])
        t = unit(cross(u1, u2))
        for sign in (1, -1):
            hyd.append(('H',) + tuple(c[k] + 1.09 * (0.577 * bis[k] + sign * 0.816 * t[k]) for k in range(3)))
    return ring + hyd


def search(name, geometry, window=25):
    """Runs the conformer search and returns the (relative energy, coordinates) of every conformer."""
    with tempfile.TemporaryDirectory(prefix='eccese_ring_') as work:
        rows = '\n'.join('%s %.5f %.5f %.5f' % tuple(a) for a in geometry)
        Path(work, name + '.sein').write_text('runtype conformers\nconf_window %d\ngeometry\n%s\nend\n' % (window, rows))
        done = subprocess.run([sys.argv[1], name + '.sein'], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        text = done.stdout.decode().replace('\r\n', '\n')
        check(done.returncode == 0, name + ' runs', text[-300:])
        if done.returncode:
            return []
        table = re.findall(r'^(\d+) -\S+ (\S+) \S+ \d \S+$', text, re.M)
        return [(float(x[1]), conformer_atoms(text, k + 1)) for k, x in enumerate(table)]


# Cyclooctane: the boat-chair is the lowest, the crown and others lie above it. The two are told apart
# by the eight ring torsions: all of one size (about 87 degrees) in the crown, 44 to 102 in the boat-chair.
found = search('cyclooctane', crown_cyclooctane())
spreads = []
for energy, xyz in found:
    tau = [abs(dihedral(xyz[i], xyz[(i + 1) % 8], xyz[(i + 2) % 8], xyz[(i + 3) % 8])) for i in range(8)]
    spreads.append(max(tau) - min(tau))
print('cyclooctane relative energies (kJ/mol):', [f[0] for f in found])
print('cyclooctane torsion spread (degrees):', ['%.0f' % x for x in spreads])
check(len(found) >= 3, 'cyclooctane gives at least three distinct ring conformers', len(found))
if found:
    check(spreads[0] > 30, 'the lowest cyclooctane conformer is boat-chair like (torsions 44 to 102, spread > 30)', spreads[0])
    check(any(x < 15 for x in spreads), 'the crown (all torsions alike, spread < 15) is among them', spreads)

# Decalin: the ring fusion stays as built. H-C-C-H over the fusion bond (atoms 1 and 2 of the library
# files) is gauche in the cis isomer and anti in the trans isomer, in every conformer found.
for kind, ok in (('cis', lambda d: abs(d) < 90), ('trans', lambda d: abs(d) > 150)):
    geo = DECALINS[kind]
    xyz = [list(a[1:]) for a in geo]
    # Fusion carbons are atoms 1 and 2 (index 0, 1); their hydrogens are the last of the four bonded atoms: 11 and 12.
    found = search(kind + 'decalin', geo)
    angles = [dihedral(x[10], x[0], x[1], x[11]) for _, x in found]
    print(kind + '-decalin: conformers', len(found), 'H-C-C-H at the fusion:', ['%.0f' % a for a in angles])
    check(len(found) >= 1 and all(ok(a) for a in angles), kind + '-decalin keeps its ring fusion in every conformer', angles)
sys.exit(1 if failed else 0)
