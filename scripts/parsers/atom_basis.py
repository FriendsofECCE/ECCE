"""Basis sets of single atoms in the text the std2<code> translators write.

A centre named by element and position in the atom list, from 1 ("H2"), is
the set of that one atom; a centre named by element is for the others.
"""

import re

from ai_common import GeneratorError


def atomIndex(symbol, number, symbols):
    i = int(number) - 1
    if not 0 <= i < len(symbols) or symbols[i].upper() != symbol.upper():
        raise GeneratorError(b'The basis set of the single atom ' + symbol + number +
                             b' has no such atom in this structure. Assign it again.\n', 255)
    return i


def atomSets(data, symbols):
    """The positions, from 0, of the atoms with a set of their own (NWChem)."""
    tags = re.findall(rb'^ *([A-Za-z]{1,2})(\d+) +(?:library\b|nelec\b|[A-Za-z]+\s*$)', data, re.M)
    return {atomIndex(symbol, number, symbols) for symbol, number in tags}


def orcaAtomBasis(data, symbols):
    """The %basis block without the atoms' own sets, and those by position:
    ORCA takes them after the atom's coordinates."""
    own = {}

    def take(match):
        i = atomIndex(match[2], match[3], symbols)
        own[i] = own.get(i, b'') + b'  ' + match[1] + match[4] + b'\n'
        return b''

    data = re.sub(rb'^(New(?:GTO|ECP)) ([A-Za-z]{1,2})(\d+)\b((?: "[^"\n]*" end|.*?\nend))\n',
                  take, data, flags=re.M | re.S)
    return data, own


def gaussianAtomBasis(data, symbols):
    """Centres by number for every element with an atom of its own set:
    Gaussian adds up the blocks that name the same centre."""
    header = re.compile(rb'^( ?)([A-Za-z]{1,2})(\d*)  0\n', re.M)
    found = list(header.finditer(data))
    own = {atomIndex(m[2], m[3], symbols) for m in found if m[3]}
    if not own:
        return data
    # A Cartesian dummy atom has no centre number.
    centre = [i + 1 - sum(s == b'X' for s in symbols[:i]) for i in range(len(symbols))]
    elements = {symbols[i].upper() for i in own}
    out = [data[:found[0].start()]]
    for m, following in zip(found, found[1:] + [None]):
        body = data[m.end():following.start() if following else len(data)]
        tail = b''
        ends = re.search(rb'^ \*\*\*\*\n', body, re.M)
        if ends:
            body, tail = body[:ends.end()], body[ends.end():]
        if m[2].upper() not in elements:
            out.append(m[0] + body + tail)
            continue
        atoms = [int(m[3]) - 1] if m[3] else [
            i for i, s in enumerate(symbols) if s.upper() == m[2].upper() and i not in own]
        # Several short lines rather than one that is too long for Gaussian.
        for first in range(0, len(atoms), 10):
            out.append(m[1] + b' '.join(b'%d' % centre[i] for i in atoms[first:first + 10]) +
                       b' 0\n' + body)
        out.append(tail)
    return b''.join(out)
