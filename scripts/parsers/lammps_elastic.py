#!/usr/bin/env python3
"""lammps_elastic.py OUTPUT: the elastic constants of a LAMMPS run that strained
its cell (md_elastic.py), from the rows ai.lammps lets it print."""
import json
import re
import sys

import md_elastic
from lammps_units import STYLES, VOLUME


def rows(path):
    """(rows for md_elastic.analyse, strain, hot, temperature of the strained cells)."""
    head, units, found, first, temperatures, word = None, None, [], None, [], md_elastic.ROW.decode()
    with open(path, errors='replace') as handle:
        for line in handle:
            w = line.split()
            mark = re.match(r'# ecce-elastic (hot|0K) strain (\S+)', line)
            if mark:
                head = mark.groups()
            elif w[:1] == ['units'] and len(w) == 2:
                units = w[1]
            elif w[:1] == [word] and len(w) == 10:
                try:
                    v = [float(x) for x in w[1:]]
                except ValueError:
                    continue
                if v[0] == int(v[0]) and v[1] > 0:       # not an average over the change of the cell
                    found.append(v)
            elif head and len(w) == 21 and w[0].isdigit():
                temperatures.append(float(w[2]))
    if not head:
        raise ValueError('this run did not strain its cell: tick Elastic constants in its settings (Run type) and run it')
    if units not in STYLES:
        raise ValueError('no conversion for the LAMMPS units "%s"' % units)
    f = STYLES[units]
    out = [[int(v[0]), v[1] * VOLUME, v[2] * f['energy']] + [p * f['pressure'] for p in v[3:]] for v in found]
    return out, float(head[1]), head[0] == 'hot', sum(temperatures) / len(temperatures) if temperatures else 0.0


def main(path):
    try:
        found, strain, hot, temperature = rows(path)
        result = md_elastic.analyse(found, strain, hot)
    except ValueError as exc:
        sys.exit(str(exc))
    print(json.dumps(dict(result._asdict(), strain=strain, hot=hot, temperature=temperature)))


if __name__ == '__main__':
    main(sys.argv[1])
