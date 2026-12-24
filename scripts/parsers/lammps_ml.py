#!/usr/bin/env python3
"""Machine-learned potentials for LAMMPS (#1177): SNAP and ACE from their own
text files, and a MACE model already converted for LAMMPS."""
import re

from lammps_data import MASSES
from lammps_reaxff import PotentialError

THEORY = 'MachineLearned'
# "mliap unified" and "mace" are the two forms of a converted MACE model.
STYLES = ('snap', 'pace', 'mliap unified', 'mace')
CONVERT = ('a MACE model must be converted first, where MACE is installed: mace_create_lammps_model '
           'FILE.model --format=mliap; then name the new .pt file')


def content(text):
    return [l.split('#')[0].split() for l in text.splitlines() if l.split('#')[0].split()]


def snap(text):
    """The elements of a .snapcoeff file."""
    try:
        rows = content(text)
        count, size = int(rows[0][0]), int(rows[0][1])
        heads = rows[1::size + 1]
        if len(rows) != 1 + count * (size + 1) or any(len(h) != 3 for h in heads):
            raise ValueError
        [float(x) for h in heads for x in h[1:]]
        return [h[0] for h in heads]
    except (IndexError, ValueError):
        raise PotentialError('this is not a SNAP coefficient file, or it is cut short')


def ace(text):
    """The elements of a .yace or .ace file."""
    found = re.search(r'(?m)^elements:[ \t]*\[?([^\]\n]*)\]?', text)
    names = re.findall(r'[A-Za-z]+', found.group(1)) if found else []
    if not names:
        raise PotentialError('this is not an ACE potential file: it names no elements')
    return names


def read(text, name):
    """The entry of a SNAP or ACE file."""
    first = text.split('\n', 1)[0]
    units = re.search(r'UNITS:\s*(\S+)', first)
    style = 'snap' if name.endswith('.snapcoeff') else 'pace'
    entry = {'file': name, 'pair_style': style, 'elements': (snap if style == 'snap' else ace)(text),
             'units': units.group(1) if units else 'metal', 'source': 'no paper named in the file'}
    odd = [e for e in entry['elements'] if e.encode() not in MASSES]
    if odd:
        raise PotentialError("its '%s' is not an element" % odd[0])
    paper = re.search(r'CITATION:\s*(.*?)\s*$', first)
    if paper:
        entry['source'] = paper.group(1)
    if entry['units'] not in ('metal', 'real'):
        raise PotentialError("its unit style '%s' is not metal or real" % entry['units'])
    return entry


def model(path):
    """The entry of a converted MACE model.  It is binary and large, so it stays
    where the job runs; LAMMPS itself compares its elements with the atoms."""
    name = re.sub(r'[^A-Za-z0-9._+-]', '_', path.rsplit('/', 1)[-1])
    if not path.startswith(('/', '~/')) or '\n' in path:
        raise PotentialError('give the whole path of the MACE model on the machine that runs LAMMPS')
    return {'file': name if name[:1].isalpha() else 'model.' + name, 'path': path, 'units': 'metal',
            'pair_style': 'mliap unified' if 'mliap' in name else 'mace', 'elements': None,
            'source': 'a MACE model of your own'}


def kind(path):
    """'text' (SNAP, ACE) or 'model' (MACE), or the reason why neither."""
    low = path.lower()
    if low.endswith(('.snapcoeff', '.yace', '.ace')):
        return 'text'
    if low.endswith('.pt'):
        return 'model'
    if low.endswith('.model'):
        raise PotentialError(CONVERT)
    raise PotentialError('the ending does not tell what kind of potential this is; ECCE takes .snapcoeff (SNAP), '
                         '.yace or .ace (ACE) and .pt (MACE, converted for LAMMPS)')


def core(text):
    """The two distances of the ZBL repulsion a SNAP potential was fitted with, or None."""
    words = text.replace(',', ' ').split()
    if not words:
        return None
    try:
        inner, outer = map(float, words)
        if 0 < inner < outer:
            return [inner, outer]
    except ValueError:
        pass
    raise PotentialError("the ZBL repulsion needs two distances in Angstrom, such as '4.0 4.8', or nothing")


def commands(entry, types, numbers):
    """(lines up to pair_style, [pair_coeff lines]); NUMBERS are the atomic numbers."""
    style, names = entry['pair_style'], ' '.join(types)
    if style == 'mliap unified':
        return 'atom_modify map yes\nnewton on\npair_style mliap unified %s 0' % entry['file'], ['pair_coeff * * ' + names]
    if style == 'mace':
        return 'atom_modify map yes\nnewton on\npair_style mace no_domain_decomposition', [
            'pair_coeff * * %s %s' % (entry['file'], names)]
    if style == 'pace':
        return 'pair_style pace', ['pair_coeff * * %s %s' % (entry['file'], names)]
    files = '%s %s' % (entry['file'], entry['parameters'])
    if not entry.get('zbl'):
        return 'pair_style snap', ['pair_coeff * * %s %s' % (files, names)]
    pairs = ['pair_coeff %d %d zbl %d %d' % (i + 1, j + 1, numbers[i], numbers[j])
             for i in range(len(types)) for j in range(i, len(types))]
    return 'pair_style hybrid/overlay zbl %g %g snap' % tuple(entry['zbl']), pairs + ['pair_coeff * * snap %s %s' % (files, names)]
