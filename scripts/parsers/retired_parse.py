"""The retired G94 orientation format has five columns, unlike later versions."""
import sys

from nwchem_parse import WS, at, match, numeric, raw, split_spaces, write
from pertab import atomicSymbol
from xtb_parse import configure_streams


def trace(input_orientation=False):
    configure_streams()
    rows, labels = [], []
    lines = iter(sys.stdin.buffer)
    # Gaussian can reorient even a single point; fixProperties picks its frame.
    for line in lines:
        if not match(rb'^\s+\d+', line):
            break
        line = line[:-1].lstrip(WS).replace(b'D', b'e')
        fields = split_spaces(line)
        z = numeric(at(fields, 1))
        # Dummy centres are not atoms. Renumber labels to match ECCE's rows.
        if z < 0:
            continue
        z = numeric(at(fields, 1), True)
        rows.append(b' '.join(at(fields, i) for i in (2, 3, 4)))
        symbol = atomicSymbol[z].encode('ascii') if z < len(atomicSymbol) else b''
        labels.append(raw(len(rows)) + b'-' + symbol)
    # With no symmetry only Input orientation exists. Keep it only when the
    # remaining block says symmetry was turned off; Standard otherwise wins.
    keep = any(match(rb'Symmetry turned off', line[:-1]) for line in lines) if input_orientation else bool(rows)
    if keep:
        write(b'key: GEOMTRACE\nsize:\n1 ' + raw(len(rows)) + b' 3\nrowlabels:\n'
              + b''.join(b' ' + label for label in labels)
              + b'\ncolumnlabels:\nX Y Z\nvalues:\n')
        for row in rows:
            write(b' ' + row + b'\n')
        write(b'units:\nHartree\nEND\n')
    if input_orientation:
        write(b'input garbage\n')
