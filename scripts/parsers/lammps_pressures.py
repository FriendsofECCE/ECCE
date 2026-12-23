#!/usr/bin/env python3
"""lammps_pressures.py OUTPUT: the pressure tensor against time from the table
of a LAMMPS output, for the viscosity: "time volume temperature xx yy zz xy xz
yz" in ps, nm^3, K and bar; "reduced" first for Lennard-Jones units."""
import sys

from lammps_units import STYLES, VOLUME

WANTED = ('Time', 'Volume', 'Temp', 'Pxx', 'Pyy', 'Pzz', 'Pxy', 'Pxz', 'Pyz')


def main(path):
    units, columns, wide, rows, table = 'lj', None, 0, {}, False
    with open(path, errors='replace') as handle:
        for line in handle:
            w = line.split()
            if w[:1] == ['units'] and len(w) == 2:
                units = w[1]
            elif w[:1] == ['Step']:
                table = True
                columns = [w.index(name) for name in WANTED] if set(WANTED) <= set(w) else None
                wide = len(w)
            elif w[:2] == ['Loop', 'time']:
                columns = None
            elif columns and len(w) == wide:
                try:
                    values = [float(w[k]) for k in columns]
                except ValueError:
                    continue
                rows[values[0]] = values    # a stage starts with the last row of the one before
    if not rows:
        sys.exit('the table of energies in this output has no pressure tensor (pxx pyy pzz pxy pxz pyz in '
                 'thermo_style)' if table else 'this output has no table of energies')
    if units != 'lj' and units not in STYLES:
        sys.exit('no conversion for the LAMMPS units "%s"' % units)
    if units == 'lj':
        print('reduced')
    f = STYLES.get(units, dict(time=1, pressure=1))
    volume = 1 if units == 'lj' else VOLUME
    for t in sorted(rows):
        v = rows[t]
        print('%.10g %.10g %.10g ' % (v[0] * f['time'], v[1] * volume, v[2]) +
              ' '.join('%.8g' % (p * f['pressure']) for p in v[3:]))


if __name__ == '__main__':
    main(sys.argv[1])
