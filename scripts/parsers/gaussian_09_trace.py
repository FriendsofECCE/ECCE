"""Geometry blocks for the legacy Gaussian 09 orientation selection."""
from gaussian_16_parse import stdin, search, sub, split, number, output, raw
from pertab import atomicSymbol


def read_block():
    rows, labels = [], []
    for line in stdin:
        if not search(rb'^\s+\d+', line):
            break
        # Drop leading blanks and use e in exponentials before splitting.
        fields = split(rb' +', sub(rb'^\s*', b'', line[:-1]).replace(b'D', b'e'))
        fields += [b''] * 6
        z = number(fields[1])
        # Dummy centres (-1) appear only in Z-Matrix orientation. Dropping
        # them keeps every frame aligned with the fragment; ghost/Bq (0)
        # centres occur consistently in all orientations and must stay.
        if z < 0:
            continue
        rows.append(b' '.join(fields[3:6]))
        # Sequential labels follow ECCE's rows after dummy centres are removed.
        symbol = atomicSymbol[int(z)] if 0 <= z < len(atomicSymbol) else ''
        labels.append(raw(len(rows)) + b'-' + symbol.encode('ascii'))
    return rows, labels


def emit_frame(rows, labels):
    output(b'key: GEOMTRACE\nsize:\n1 ' + raw(len(rows)) + b' 3\nrowlabels:\n' +
           b''.join(b' ' + label for label in labels) + b'\ncolumnlabels:\nX Y Z\nvalues:\n' +
           b''.join(b' ' + row + b'\n' for row in rows) + b'units:\nHartree\nEND\n')
