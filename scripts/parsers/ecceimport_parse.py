"""Shared Geometry block reader for the two EcceImport formats."""
import re
import sys

from nwchem_parse import match, numeric, raw, write, chomp, split_spaces, at


def geometry(source):
    source.readline()  # atom count
    source.readline()  # title
    coords = []
    for line in source:
        if match(rb'}', line):
            break
        row = split_spaces(chomp(line).strip(b' '))
        coords.extend(at(row, i) for i in (1, 2, 3))
    count = len(coords) // 3
    # Print out the data in standard format.
    if count:
        write(b'key: GEOMTRACE\nsize:\n1 ' + raw(count) + b' 3\nrowlabels:\n' +
              b''.join(raw(i) + b' ' for i in range(count)) + b'\ncolumnlabels:\nX Y Z\nvalues:\n')
        for i, value in enumerate(coords):
            write(raw('%.15e' % numeric(value)) + b' ')
            if i % 3 == 2:
                write(b'\n')
        write(b'END\n')


def run(all_properties):
    source = sys.stdin.buffer
    if not all_properties:
        source.readline()  # key line
        geometry(source)
        return
    for line in source:
        if match(rb'Geometry', line, re.I):
            geometry(source)
        else:
            for name, key in ((b'TotalEnergy', b'TEVEC'), (b'Pressure', b'PRESSVEC'),
                              (b'Temperature', b'TEMPVEC'), (b'Time', b'TIMEVEC'),
                              (b'Kinetic', b'KEVEC'), (b'Potential', b'PEVEC')):
                if match(name, line, re.I):
                    # chop removes the final byte even on an unterminated record.
                    value = match(rb'\s*', line[:-1])
                    row = split_spaces(line[:-1][value.end():])
                    write(b'key: ' + key + b'\nsize:\n1\nvalues:\n' + at(row, 1) + b'\nEND\n')
                    break
