"""Read the Gaussian general-basis echo into ECCE's standard basis model.

The file is in the current directory. Each centre (number or atomic
symbol) maps to [orbital type, contraction rows] pairs; each row holds an
exponent followed by its S/P/... coefficients. Fields remain raw bytes.
"""

import math
import re

from nwchem_parse import numeric


def getGaussianGBS(mvmFile, filename):
    # Open the basis first, as the original reader did.
    with open(filename, 'rb') as basis, open(mvmFile, 'rb') as molecule:
        centers = []
        for line in molecule:
            if re.search(rb'^atom_list:', line, re.ASCII):
                for line in molecule:
                    # chop removes the final byte even on an unterminated row.
                    line = re.sub(rb'^\s*(.*)\s*$', rb'\1', line[:-1],
                                  flags=re.ASCII)
                    centers.append(line.split(b' ')[0])

        gbs, group, orbitals = {}, [], []
        reading = False
        for line in basis:
            # Strip comments beginning with #, then trailing ASCII blanks.
            line = re.sub(rb'#.*$', b'', line, flags=re.ASCII)
            line = re.sub(rb'\s+$', b'', line, flags=re.ASCII)
            coords = re.search(rb'General basis read from cards:\s*\((.*)\)\s*',
                               line, re.ASCII)
            if coords:
                # Gaussian 98 can assign spherical higher orbitals; Gaussian
                # 94 supports spherical D and F only.
                if re.search(rb'6D|10F|15G|21H|28I', coords[1], re.ASCII):
                    gbs['coordinants'] = b'cartesian'
                elif re.search(rb'5D|7F|9G|11H|13I', coords[1], re.ASCII):
                    gbs['coordinants'] = b'spherical'

            center = re.search(rb'^\s*Centers:\s*(.*)$', line, re.ASCII)
            if center:
                reading = True
                # One group can contain different elements. Long centre
                # lists wrap across consecutive Centers: lines before the
                # shared basis name; reset only at the group's **** mark.
                # Named-library groups have no expanded primitives here;
                # this numerical reader cannot reconstruct those names.
                for token in re.split(rb'\s+', center[1], flags=re.ASCII):
                    if token:
                        # Subtract before truncation: fractional centre
                        # numbers inherit Perl's array-index coercion too.
                        center = numeric(token) - 1
                        # Positive overflow becomes Perl's last array index;
                        # negative overflow addresses no existing centre.
                        index = (-1 if center == math.inf else
                                 int(center) if math.isfinite(center) else len(centers))
                        group.append(centers[index] if -len(centers) <= index < len(centers)
                                     else b'')

            shell = re.search(rb'\s*(\w+)\s+(\d+)\s+1\.00$', line, re.ASCII)
            if reading and shell:
                rows = []
                for _ in range(numeric(shell[2], True)):
                    row = basis.readline()[:-1]
                    captures = (b'', b'') if b'D' in row else shell.groups()
                    row = row.replace(b'D', b'E', 1)
                    primitive = re.search(rb'^\s*Exponent=\s+(.*)\s+Coefficients=\s+(.*)\s*',
                                          row, re.ASCII)
                    # Each row inherits the shell captures. A successful D
                    # substitution clears them even if the row regex fails;
                    # keep Perl's incomplete-row behaviour byte for byte.
                    if primitive:
                        captures = primitive.groups()
                    exponent, coefficients = captures
                    parts = re.split(rb'\s+', coefficients, flags=re.ASCII) if coefficients else []
                    while parts and not parts[-1]:
                        parts.pop()
                    rows.append([exponent] + parts)
                orbitals.append([shell[1], rows])

            if re.search(rb'\*\*\*\*', line, re.ASCII):
                if reading:
                    # Store the shared contractions once for every distinct
                    # element, rather than silently losing mixed groups.
                    for symbol in group:
                        gbs[symbol] = list(orbitals)
                    orbitals = []
                group = []
                reading = False
    return {'gbs': gbs}
