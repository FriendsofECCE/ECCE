#!/usr/bin/env python3
"""LAMMPS' unit styles in the units ECCE's MD properties have, those of the
GROMACS parser: kJ/mol, ps, bar, nm^3, kg/m^3, K."""
import os
import sys

KJ_PER_EV = 96.48533212
STYLES = {
    'real': dict(energy=4.184, time=0.001, pressure=1.01325),
    'metal': dict(energy=KJ_PER_EV, time=1.0, pressure=1.0),
}
VOLUME = 0.001           # A^3
DENSITY = 1000.0         # g/cm^3


def style(folder):
    """The factors of the job's unit style, None for reduced Lennard-Jones
    units ("lj", no physical unit).  A style not known stops the script: its
    numbers must not be stored with a wrong unit."""
    try:
        with open(os.path.join(folder, 'lammpsUnits')) as handle:
            name = handle.read().strip()
    except OSError:
        name = ''
    if name == 'lj':
        return None
    if name not in STYLES:
        sys.stderr.write("lammps: no conversion for the unit style '%s'\n" % name)
        sys.exit(1)
    return STYLES[name]


def emit(key, value, units=''):
    print('key: %s\nsize:\n1\nvalues:\n%.10g' % (key, value) + ('\nunits:\n' + units if units else '') + '\nEND')
