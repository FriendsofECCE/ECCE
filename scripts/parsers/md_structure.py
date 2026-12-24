"""The structure a job's input makes itself, for Launch (adoptMadeStructure).

A <code>.launchpp gives main() a function that turns the input into the text of
a structure, or None where the calculation already has it.
"""
import sys

from xtb_parse import configure_streams, options

FILE = 'ecce-structure.mvm'


# By what the bead is, as the first letters of its type: water, ions, choline and
# other charged beads, phosphate, polar, linker, tail.
COLOURS = [('W', '#7fb2e5'), ('TQ', '#8a4fc7'), ('SQ', '#8a4fc7'), ('Q1', '#3050f8'), ('Q', '#ff8000'),
           ('P', '#2f9e77'), ('N', '#e04040'), ('C1', '#b0b0a0'), ('C', '#8c8c4a'), ('X', '#40a040')]


def beadColour(kind):
    # A small or tiny bead (S, T) has the colour of the regular one.
    names = (kind, kind.lstrip('ST'))
    return next((c for start, c in COLOURS if any(n.startswith(start) for n in names)), '#c0c0c0')


def mvm(title, cell, atoms, bonds, beads=(), kinds=None, unit='sigma'):
    """chemsys.mvm text. CELL has three vectors from the origin, ATOMS are
    (symbol, position), BONDS pairs that count from 1; BEADS are the lines of
    the bead types and KINDS the type of each atom, from 1 (all of type 1 without it).
    A bead model's lengths are in sigma; an empty UNIT says Angstrom."""
    out = ['title: ' + title, 'type: molecule'] + ['length_unit: ' + unit] * bool(beads and unit) + ['lattice_vectors:']
    out += [' '.join('%.10f' % x for x in row) for row in cell]
    out += ['num_atoms: %d' % len(atoms), 'atom_info: symbol cart', 'atom_list:']
    out += ['%s %.10f %.10f %.10f' % ((s,) + tuple(r)) for s, r in atoms]
    # No empty bond list: ECCE's reader refused one up to 9.7.
    out += (['num_bonds: %d' % len(bonds), 'bond_list:'] if bonds else []) + ['%s %s 1' % tuple(b) for b in bonds]
    if beads:
        out += ['bead_types: %d' % len(beads)] + list(beads) + ['bead_list:'] + [str(k) for k in kinds or [1] * len(atoms)]
    return '\n'.join(out) + '\n'


def main(structure):
    configure_streams()
    values = {}
    opts, args = options("p:v", sys.argv[1:], values)
    if "v" in opts:
        print("Revision: 1.0")
        return
    if not values.get('p'):
        return
    with open(values['p'], encoding='latin-1') as f:
        name = next((line.split(':', 1)[1].strip() for line in f if line.startswith('inputFile:')), '')
    with open(name, encoding='latin-1') as f:
        made = structure(f.read())
    if made:
        with open(FILE, 'w', encoding='latin-1') as f:
            f.write(made)
