"""LAMMPS Molecular with its system built in ECCE (#1550): topol.top and
conf.gro written into a folder on this computer by the builders GROMACS
Prepare uses (gmx_box.py for a box of molecules, minff_topology.py for a
mineral), so that the folder is read as a prepared one and no GROMACS is
needed anywhere.  Each builder returns (what the deck says, a warning or '')."""

import base64
import math
import os
import subprocess
import sys
from pathlib import Path

import gmx_box

FOLDER, BOX, MINERAL = (b'a GROMACS run folder', b'a box of molecules', b'the structure shown, as a mineral (MINFF)')
SOURCES = (FOLDER, BOX, MINERAL)
FORCE_FIELDS = (b'oplsaa', b'amber99sb-ildn', b'charmm27', b'gromos54a7')
WATERS = (b'spce', b'tip3p', b'tip4p', b'tip4pew', b'spc')
KINDS = (b'water', b'salt', b'lj', b'mol')
MINFF_WATERS = (b'opc3', b'opc', b'spce', b'tip3p', b'tip4pew')
# Lone atoms of these elements are ions; every other atom without a water
# around it belongs to the mineral (Ca or Mg can be either and stay mineral).
IONS = {'Li', 'Na', 'K', 'Rb', 'Cs', 'F', 'Cl', 'Br', 'I'}


class BuildError(Exception):
    pass


def molecule(path, which):
    """The MOL key of gmx_box: the .itp and the .gro of the same name beside it."""
    itp = Path(os.path.expanduser(path.strip()))
    gro = itp.with_suffix('.gro')
    if not path.strip():
        raise BuildError('name the topology (.itp) of molecule %s; its .gro must be beside it' % which)
    if not itp.is_file() or not gro.is_file():
        raise BuildError('molecule %s needs %s and %s on this computer' % (which, itp, gro))
    text = itp.read_text(encoding='utf-8', errors='replace') + '\n=GRO=\n' + gro.read_text(encoding='utf-8', errors='replace')
    return base64.b64encode(text.encode('utf-8')).decode('ascii')


def box(keys, folder, ff='oplsaa', water='spce'):
    """A box of one or two kinds of molecules, packed as GROMACS Prepare packs it.
    KEYS are gmx_box's (KIND1, N1, RHO, ...) with MOL1/MOL2 as paths."""
    keys = dict(keys)
    for k in ('MOL1', 'MOL2'):
        n = k[-1]
        keys[k] = molecule(keys[k], n) if keys.get('KIND' + n) == 'mol' else ''
    try:
        species, edge, _, top, _ = gmx_box.build(keys, ff=ff, water=water)
    except gmx_box.BoxError as e:
        raise BuildError(str(e))
    if sum(s['n'] * s['atoms'] for s in species) > gmx_box.MAX_PLACED:
        raise BuildError('a box packed in ECCE holds at most %d atoms' % gmx_box.MAX_PLACED)
    gro, counts = gmx_box.pack(species, edge)
    warn = gmx_box.shortfall(species, counts, edge)
    species = [dict(s, n=c) for s, c in zip(species, counts) if c]
    rho = sum(s['n'] * s['mass'] for s in species) / gmx_box.PER_NM3 / edge ** 3
    top += ['', '[ system ]', 'Box of molecules', '', '[ molecules ]'] + ['%s %d' % (s['name'], s['n']) for s in species]
    Path(folder, 'topol.top').write_text('\n'.join(top) + '\n', encoding='utf-8')
    Path(folder, 'conf.gro').write_text('\n'.join(gro) + '\n', encoding='utf-8')
    said = gmx_box.summary(species, edge, rho, dict(vacuum=0))
    return 'a box of molecules built in ECCE (%s, %s water): %s' % (ff, water, said), warn


def waters(atoms):
    """Index of the O of every water: an O whose two nearest H are within 1.25 A
    and nearer to it than to any other O."""
    o = [i for i, (s, _) in enumerate(atoms) if s == 'O']
    h = [i for i, (s, _) in enumerate(atoms) if s == 'H']
    owner = {}
    for j in h:
        d, i = min((math.dist(atoms[i][1], atoms[j][1]), i) for i in o) if o else (99, None)
        if d < 1.25:
            owner.setdefault(i, []).append(j)
    return {i: js for i, js in owner.items() if len(js) == 2}


def gro_text(atoms, cell):
    """The structure as a .gro with residues minff_topology.py splits by: SOL,
    one residue per ion, MIN for the rest."""
    wat = waters(atoms)
    hydrogens = {j for js in wat.values() for j in js}
    rows, res = [], 0
    mineral = [i for i, (s, _) in enumerate(atoms) if i not in wat and i not in hydrogens and s not in IONS]
    groups = [('MIN', mineral)] if mineral else []
    groups += [(atoms[i][0].upper(), [i]) for i, (s, _) in enumerate(atoms) if s in IONS]
    groups += [('SOL', [i] + js) for i, js in sorted(wat.items())]
    for name, members in groups:
        res += 1
        for i in members:
            s, r = atoms[i]
            label = s if name != 'SOL' else ('OW' if s == 'O' else 'HW')
            rows.append('%5d%-5.5s%5.5s%5d%8.3f%8.3f%8.3f' % (res % 100000, name, label, (len(rows) + 1) % 100000,
                                                         *(x / 10 for x in r)))
    a, b, c = [[x / 10 for x in v] for v in cell]
    last = '%10.5f%10.5f%10.5f' % (a[0], b[1], c[2])
    if any(abs(x) > 1e-6 for x in (a[1], a[2], b[0], b[2], c[0], c[1])):
        last += '%10.5f%10.5f%10.5f%10.5f%10.5f%10.5f' % (a[1], a[2], b[0], b[2], c[0], c[1])
    return '\n'.join(['Structure for MINFF', str(len(rows))] + rows + [last]) + '\n'


def mineral(atoms, cell, folder, angle='500', water='opc3'):
    """The structure shown, typed by minff_topology.py system: the mineral as one
    molecule, waters as the water model, ions from min.ff.  Nothing is moved."""
    if not cell:
        raise BuildError('a mineral needs a periodic cell; add one in the Periodic Builder')
    structure = Path(folder, 'structure.gro')
    structure.write_text(gro_text(atoms, cell), encoding='utf-8')
    home = os.environ.get('ECCE_HOME') or str(Path(__file__).resolve().parents[2])
    run = subprocess.run([sys.executable, os.path.join(home, 'scripts', 'minff_topology.py'), 'system', str(structure),
                          '-o', str(folder), '--gui', '--angle-k', angle, '--water', water],
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    structure.unlink()
    if run.returncode:
        said = [l for l in run.stderr.splitlines() if l.strip()]
        raise BuildError('MINFF could not type the structure: ' + (said[-1] if said else 'no message'))
    n = len(waters(atoms))
    return 'the structure shown, typed by MINFF (k = %s kJ/mol/rad^2) with %d %s waters, built in ECCE' % (angle, n, water), ''
