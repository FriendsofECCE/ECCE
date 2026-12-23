"""The structure a job's input makes itself, for Launch (adoptMadeStructure).

A <code>.launchpp gives main() a function that turns the input into the text of
a structure, or None where the calculation already has it.
"""
import sys

from xtb_parse import configure_streams, options

FILE = 'ecce-structure.mvm'


def mvm(title, cell, atoms, bonds, beads=()):
    """chemsys.mvm text. CELL has three vectors from the origin, ATOMS are
    (symbol, position), BONDS pairs that count from 1; BEADS, the lines of the
    bead types, says that lengths are in sigma and every atom is a bead of type 1."""
    out = ['title: ' + title, 'type: molecule'] + ['length_unit: sigma'] * bool(beads) + ['lattice_vectors:']
    out += [' '.join('%.10f' % x for x in row) for row in cell]
    out += ['num_atoms: %d' % len(atoms), 'atom_info: symbol cart', 'atom_list:']
    out += ['%s %.10f %.10f %.10f' % ((s,) + tuple(r)) for s, r in atoms]
    out += ['num_bonds: %d' % len(bonds), 'bond_list:'] + ['%s %s 1' % tuple(b) for b in bonds]
    if beads:
        out += ['bead_types: %d' % len(beads)] + list(beads) + ['bead_list:'] + ['1'] * len(atoms)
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
