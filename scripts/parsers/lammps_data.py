#!/usr/bin/env python3
"""What ai.lammps knows of LAMMPS itself: units, masses and the data file.

The dialogs give every quantity in one fixed unit (kcal/mol, Angstrom, fs, K,
bar), whatever the LAMMPS unit style; the factors here take them to it.
"""
import math

# Unit style -> LAMMPS units per dialog unit.  LAMMPS' own constants:
# 1 eV = 23.060549 kcal/mol, 1 atm = 1.01325 bar.
UNITS = {
    b'real': dict(energy=1.0, time=1.0, pressure=1 / 1.01325,
                  text=b'energy kcal/mol, length Angstrom, time fs, pressure atm, temperature K'),
    b'metal': dict(energy=1 / 23.060549, time=0.001, pressure=1.0,
                   text=b'energy eV, length Angstrom, time ps, pressure bar, temperature K'),
}

# Standard atomic weights; unstable elements the longest-lived isotope.
MASSES = {
    b'H': 1.00794, b'He': 4.002602, b'Li': 6.941, b'Be': 9.012182, b'B': 10.811, b'C': 12.0107,
    b'N': 14.0067, b'O': 15.9994, b'F': 18.9984032, b'Ne': 20.1797, b'Na': 22.98976928, b'Mg': 24.3050,
    b'Al': 26.9815386, b'Si': 28.0855, b'P': 30.973762, b'S': 32.065, b'Cl': 35.453, b'Ar': 39.948,
    b'K': 39.0983, b'Ca': 40.078, b'Sc': 44.955912, b'Ti': 47.867, b'V': 50.9415, b'Cr': 51.9961,
    b'Mn': 54.938045, b'Fe': 55.845, b'Co': 58.933195, b'Ni': 58.6934, b'Cu': 63.546, b'Zn': 65.38,
    b'Ga': 69.723, b'Ge': 72.64, b'As': 74.92160, b'Se': 78.96, b'Br': 79.904, b'Kr': 83.798,
    b'Rb': 85.4678, b'Sr': 87.62, b'Y': 88.90585, b'Zr': 91.224, b'Nb': 92.90638, b'Mo': 95.96,
    b'Tc': 98.0, b'Ru': 101.07, b'Rh': 102.90550, b'Pd': 106.42, b'Ag': 107.8682, b'Cd': 112.411,
    b'In': 114.818, b'Sn': 118.710, b'Sb': 121.760, b'Te': 127.60, b'I': 126.90447, b'Xe': 131.293,
    b'Cs': 132.9054519, b'Ba': 137.327, b'La': 138.90547, b'Ce': 140.116, b'Pr': 140.90765, b'Nd': 144.242,
    b'Pm': 145.0, b'Sm': 150.36, b'Eu': 151.964, b'Gd': 157.25, b'Tb': 158.92535, b'Dy': 162.500,
    b'Ho': 164.93032, b'Er': 167.259, b'Tm': 168.93421, b'Yb': 173.054, b'Lu': 174.9668, b'Hf': 178.49,
    b'Ta': 180.94788, b'W': 183.84, b'Re': 186.207, b'Os': 190.23, b'Ir': 192.217, b'Pt': 195.084,
    b'Au': 196.966569, b'Hg': 200.59, b'Tl': 204.3833, b'Pb': 207.2, b'Bi': 208.98040, b'Po': 209.0,
    b'At': 210.0, b'Rn': 222.0, b'Fr': 223.0, b'Ra': 226.0, b'Ac': 227.0, b'Th': 232.03806,
    b'Pa': 231.03588, b'U': 238.02891, b'Np': 237.0, b'Pu': 244.0, b'Am': 243.0, b'Cm': 247.0,
}


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


class Box:
    """The simulation box in LAMMPS' form: a along x, b in the xy plane.
    A cell drawn otherwise is rotated, and the atoms with it."""

    def __init__(self, cell):
        a, b, c = cell
        volume = dot(cross(a, b), c)
        if abs(volume) < 1e-6:
            raise ValueError('the unit cell has no volume')
        if volume < 0:
            raise ValueError('the lattice vectors are left-handed, which LAMMPS does not take; '
                             'swap two of them in the Periodic Builder')
        self.cell = cell
        self.volume = volume
        lx = math.sqrt(dot(a, a))
        xy = dot(a, b) / lx
        ly = math.sqrt(dot(b, b) - xy * xy)
        xz = dot(a, c) / lx
        yz = (dot(b, c) - xy * xz) / ly
        lz = math.sqrt(dot(c, c) - xz * xz - yz * yz)
        self.lengths = [lx, ly, lz]
        self.tilt = [0.0 if abs(t) < 1e-9 else t for t in (xy, xz, yz)]
        self.vectors = [[lx, 0.0, 0.0], [xy, ly, 0.0], [xz, yz, lz]]
        self.rotated = max(abs(p - q) for u, v in zip(cell, self.vectors) for p, q in zip(u, v)) > 1e-4

    def place(self, r):
        """The position in the rotated frame, not wrapped into the box."""
        if not self.rotated:
            return list(r)
        a, b, c = self.cell
        f = [dot(cross(b, c), r) / self.volume, dot(cross(c, a), r) / self.volume,
             dot(cross(a, b), r) / self.volume]
        return [sum(f[i] * self.vectors[i][k] for i in range(3)) for k in range(3)]

    def lines(self):
        rows = ['0.0 %.10f %slo %shi' % (length, n, n) for length, n in zip(self.lengths, 'xyz')]
        if any(self.tilt):
            rows.append('%.10f %.10f %.10f xy xz yz' % tuple(self.tilt))
        return rows
