#!/usr/bin/env python3
"""lammps_energies.py OUTPUT: the thermo table of a LAMMPS output for MD
Analysis' energy, in the units of ECCE's MD properties (lammps_units.py).

Prints "units real|metal|lj", "production TIME" if the run was equilibrated
first, a line "term NAME KIND" per column (KIND energy, temperature, pressure,
volume or density) and "row TIME VALUE..." per row. Times in ps, energies in
kJ/mol, K, bar, nm^3, kg/m^3; Lennard-Jones units stay reduced (the energies
per atom, as LAMMPS prints them). Tables without a time (minimisation) are
left out."""
import re
import sys

from lammps_units import DENSITY, STYLES, VOLUME

# Thermo keyword: (name, kind); the names of ECCE-MD's table.
TERMS = (('Temp', 'Temperature', 'temperature'), ('PotEng', 'Potential', 'energy'),
         ('KinEng', 'Kinetic', 'energy'), ('TotEng', 'Total', 'energy'), ('Press', 'Pressure', 'pressure'),
         ('Volume', 'Volume', 'volume'), ('Density', 'Density', 'density'))


def main(path):
    units, columns, wide, rows, production, names = 'lj', None, 0, {}, None, None
    with open(path, errors='replace') as handle:
        for line in handle:
            w = line.split()
            stage = re.match(r'# ecce-stage production from step (\d+)', line)
            if stage:
                production = int(stage.group(1))
            if w[:1] == ['units'] and len(w) == 2:
                units = w[1]
            elif w[:1] == ['Step']:
                here = [t for t in TERMS if t[0] in w]
                columns = None
                if 'Time' in w and here:
                    # A later stage keeps the columns of the first.
                    names = names or here
                    if all(t[0] in w for t in names):
                        columns = [0, w.index('Time')] + [w.index(t[0]) for t in names]
                wide = len(w)
            elif w[:2] == ['Loop', 'time']:
                columns = None
            elif columns and len(w) == wide:
                try:
                    values = [float(w[k]) for k in columns]
                except ValueError:
                    continue
                rows[values[1]] = values    # a stage starts with the last row of the one before
    if not rows:
        sys.exit('this output has no table of energies against time')
    if units != 'lj' and units not in STYLES:
        sys.exit('no conversion for the LAMMPS units "%s"' % units)
    f = STYLES.get(units)
    scale = {'energy': f['energy'], 'pressure': f['pressure'], 'volume': VOLUME, 'density': DENSITY,
             'temperature': 1} if f else {}
    print('units ' + units)
    start = [t for t, v in rows.items() if production is not None and v[0] >= production]
    if start:
        print('production %.10g' % (min(start) * (f['time'] if f else 1)))
    for _, name, kind in names:
        print('term %s %s' % (name, kind))
    for t in sorted(rows):
        v = rows[t]
        print('row %.10g ' % (t * (f['time'] if f else 1)) +
              ' '.join('%.10g' % (x * scale.get(kind, 1)) for x, (_, _, kind) in zip(v[2:], names)))


if __name__ == '__main__':
    main(sys.argv[1])
