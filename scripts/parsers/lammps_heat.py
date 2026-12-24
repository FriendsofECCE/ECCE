#!/usr/bin/env python3
"""lammps_heat.py OUTPUT: what a LAMMPS run for the thermal conductivity printed.
From a gradient the result of md_heat.py as JSON; from the fluctuations the heat
fluxes for mdanalysis --thermal, after a line "fluxes"."""
import json
import sys

import md_heat
from lammps_units import STYLES, VOLUME


def rows(path):
    """(way, rows in ECCE's units, notes, factor of the temperature profile)."""
    way, units, found, note = None, None, [], []
    words = {md_heat.FLUX.decode(): 7, md_heat.PROFILE.decode(): 5 + md_heat.LAYERS}
    with open(path, errors='replace') as handle:
        for line in handle:
            w = line.split()
            if w[:2] == ['#', 'ecce-heat'] and len(w) > 2:
                way = w[2]
                note = [' '.join(w[3:])] if len(w) > 3 else []
            elif w[:1] == ['units'] and len(w) == 2:
                units = w[1]
            elif w and words.get(w[0]) == len(w):
                try:
                    found.append([float(x) for x in w[1:]])
                except ValueError:
                    continue
    if not way:
        raise ValueError('this run was not made for the thermal conductivity: choose it in the settings (Run type) and run it')
    if units not in STYLES:
        raise ValueError('no conversion for the LAMMPS units "%s"' % units)
    f = STYLES[units]
    if way == 'fluctuations':
        # A length per time of LAMMPS is 0.1 nm per f['time'] ps.
        flux = f['energy'] * 0.1 / f['time']
        return way, [[r[0] * f['time'], r[1] * VOLUME, r[2]] + [x * flux for x in r[3:]] for r in found], note
    return way, [[r[0] * f['time'], r[1] * f['energy'], r[2] * VOLUME, r[3] * 0.1] + r[4:] for r in found], note


def main(path):
    try:
        way, found, notes = rows(path)
        if way == 'gradient':
            print(json.dumps(dict(md_heat.analyse(found)._asdict(), notes=notes)))
            return
        if not found:
            raise ValueError('the run stopped before its first heat flux')
    except ValueError as exc:
        sys.exit(str(exc))
    print('fluxes')
    for note in notes:
        print('note ' + note)
    for r in found:
        print(' '.join('%.10g' % x for x in r))


if __name__ == '__main__':
    main(sys.argv[1])
