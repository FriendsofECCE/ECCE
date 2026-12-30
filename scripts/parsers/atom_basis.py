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


def ecpAtoms(basis, ecp, symbols):
    """Per element with a set for a single atom, {position: has a potential}.

    basis and ecp are the centres the input names, in upper case.
    """
    found = {}
    for i, symbol in enumerate(symbols):
        element = symbol.upper()
        tag = element + b'%d' % (i + 1)
        found.setdefault(element, {})[i] = (tag if tag in basis else element) in ecp
    own = {re.sub(rb'\d+$', b'', tag) for tag in basis if tag[-1:].isdigit()}
    return {element: atoms for element, atoms in found.items() if element in own}


def nwchemEcp(data, symbols):
    """NWChem gives the potential of any atom to all atoms of the element that
    have none of their own, so an element mixing both kinds is refused."""
    block = re.search(rb'^ECP\n(.*?)^END\n', data, re.M | re.S)
    if not block:
        return data
    centre = rb'^ *([A-Za-z]{1,2}\d*) +(?:library\b|nelec\b)'
    ecp = {tag.upper() for tag in re.findall(centre, block[1], re.M)}
    basis = {tag.upper() for tag in re.findall(
        rb'^ *([A-Za-z]{1,2}\d*) +(?:library\b|[A-Za-z]+\s*$)', data[:block.start()], re.M)}
    text = block[1]
    for element, atoms in ecpAtoms(basis, ecp, symbols).items():
        if len(set(atoms.values())) == 2:
            # The atom that differs from its element, or from the others' own sets.
            i = next(i for i in atoms if element + b'%d' % (i + 1) in basis and
                     atoms[i] != (element in ecp))
            name = symbols[i].capitalize()
            raise GeneratorError(
                b'Atom %s%d (number %d in the atom list) has a basis set %s a core potential while '
                b"other %s atoms have %s; NWChem can't calculate that. Give all %s atoms a potential, "
                b'or none.\n' % (name, i + 1, i + 1, b'with' if atoms[i] else b'without',
                                name, b'none' if atoms[i] else b'one', name), 255)
        if element in ecp and not any(atoms.values()):
            # Every atom has a set of its own: the element's potential is unused.
            text = re.sub(rb'^ *' + element + rb' +(?:library\b[^\n]*\n|nelec\b.*?(?=^ *\w+ +nelec\b|\Z))',
                          b'', text, flags=re.M | re.S | re.I)
    if text == block[1]:
        return data
    return data[:block.start()] + (b'ECP\n' + text + b'END\n' if text.strip() else b'') + data[block.end():]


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
    for i in own:
        # The element's potential would go to this atom too.
        if b'NewECP' not in own[i] and re.search(rb'^NewECP ' + symbols[i] + rb'$', data, re.M | re.I):
            own[i] = b'  DelECP\n' + own[i]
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


def ghostBasis(data):
    """Every tag of each basis block again as bq<tag>, for NWChem's bsse
    ghosts, which stop with "no basis on ghost atom" otherwise. ECP blocks are
    left alone: a ghost has no core electrons."""
    out, copies, tags, inside, current = [], [], set(), False, None
    for line in data.splitlines(True):
        if not inside:
            inside = bool(re.match(rb'^\s*basis\b', line, re.I))
            copies, tags, current = [], set(), None
            out.append(line)
            continue
        if re.match(rb'^\s*end\s*$', line, re.I):
            # An entry the structure's own Bq atoms already have stays single.
            out += [row for name, body in copies if name not in tags for row in body]
            out.append(line)
            inside = False
            continue
        out.append(line)
        library = re.match(rb'^(\s*)(\S+)(\s+library\s+)(.*\n?)', line, re.I)
        head = re.match(rb'^(\s*)([A-Za-z][A-Za-z]?\d*)(\s+(?:sp|[spdfghikl])\s*\n?)$', line, re.I)
        tag = (library or head)[2] if library or head else None
        if tag is not None:
            tags.add(tag.lower())
            if tag.lower().startswith(b'bq'):
                current = None
                continue
        if library:
            gap, _, word, rest = library.groups()
            if rest.startswith(b'"'):
                rest = re.match(rb'[A-Za-z]+', tag)[0] + b' ' + rest
            copies.append((b'bq' + tag.lower(), [gap + b'bq' + tag + word + rest]))
            current = None
        elif head:
            current = (b'bq' + tag.lower(), [head[1] + b'bq' + tag + head[3]])
            copies.append(current)
        elif current is not None:
            current[1].append(line)
    return b''.join(out)
