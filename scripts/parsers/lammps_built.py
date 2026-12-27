"""LAMMPS Molecular with its system built in ECCE (#1550): topol.top and
conf.gro written into a folder on this computer by the builders GROMACS
Prepare uses (gmx_box.py for a box of molecules, minff_topology.py for a
mineral), so that the folder is read as a prepared one and no GROMACS is
needed anywhere.  Each builder returns (what the deck says, a warning or '')."""

import base64
import json
import math
import os
import subprocess
import sys
from pathlib import Path

import gmx_box
import md_ions

FOLDER, BOX, MINERAL = (b'a GROMACS run folder', b'a box of molecules', b'the structure shown, as a mineral (MINFF)')
SOURCES = (FOLDER, BOX, MINERAL)
FORCE_FIELDS = (b'oplsaa', b'amber99sb-ildn', b'charmm27', b'gromos54a7')
WATERS = (b'spce', b'tip3p', b'tip4p', b'tip4pew', b'spc')
KINDS = (b'water', b'salt', b'lj', b'mol')
MINFF_WATERS = (b'opc3', b'opc', b'spce', b'tip3p', b'tip4pew')
IONS_NONE, IONS_NEUTRAL, IONS_SALT = (b'none', b'to neutralise', b'to neutralise, with salt')
MINFF_IONS = (IONS_NONE, IONS_NEUTRAL, IONS_SALT)
CATIONS = (b'Na', b'Li', b'K', b'Rb', b'Cs', b'Mg', b'Ca')
ANIONS = (b'Cl', b'F', b'Br', b'I')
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


def mineral(atoms, cell, folder, angle='500', water='opc3', ions='none', salt=0.15, cation='Na', anion='Cl',
            distance=0.6):
    """The structure shown, typed by minff_topology.py system: the mineral as one
    molecule, waters as the water model, ions from min.ff.  Nothing is moved; IONS
    ('to neutralise', 'to neutralise, with salt') swaps waters for ions as genion
    would, each at least DISTANCE nm from the rest."""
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
    said = 'the structure shown, typed by MINFF (k = %s kJ/mol/rad^2) with %d %s waters, built in ECCE' % (angle, n, water)
    if ions == 'none':
        return said, ''
    more, warn = add_ions(folder, ions, salt, cation, anion, distance)
    return said + '; ' + more, warn


def add_ions(folder, ions, salt, cation, anion, distance):
    """Waters of folder/conf.gro swapped for ions, topol.top following.  Returns
    (what was added, a warning or '')."""
    sys.path.insert(0, os.path.join(os.environ.get('ECCE_HOME') or str(Path(__file__).resolve().parents[2]), 'scripts'))
    import minff_topology
    folder = Path(folder)
    known = minff_topology.ion_molecules(str(folder))
    for name in (cation, anion):
        if name not in known:
            raise BuildError('min.ff has no ion %s' % name)
    (_, pq), (_, nq) = known[cation], known[anion]
    if pq <= 0 or nq >= 0:
        raise BuildError('the cation %s and the anion %s must have charges of opposite sign' % (cation, anion))
    qtot = json.loads((folder / 'minff.json').read_text(encoding='utf-8'))['total_charge']
    gro = (folder / 'conf.gro').read_text(encoding='utf-8')
    top = (folder / 'topol.top').read_text(encoding='utf-8')
    conc = salt if ions == 'to neutralise, with salt' else 0.0
    n_pos, n_neg = md_ions.counts(qtot, md_ions.volume(gro.splitlines()[-1]), conc, int(pq), int(nq), True)
    what = '+ %d %s, %d %s %s' % (n_pos, cation, n_neg, anion, ions)
    if not n_pos + n_neg:
        return what + ' (the total charge is %g)' % qtot, ''
    try:
        if md_ions.read_molecules(top) != md_ions.runs(md_ions.read_gro(gro)[1]):
            raise BuildError('the topology and the structure of the mineral list different molecules')
        gro, runs = md_ions.add(gro, [(cation, known[cation][0], n_pos), (anion, known[anion][0], n_neg)],
                                distance)
    except md_ions.IonError as exc:
        raise BuildError(str(exc))
    (folder / 'conf.gro').write_text(gro, encoding='utf-8')
    (folder / 'topol.top').write_text(md_ions.rewrite_molecules(top, runs), encoding='utf-8')
    left = md_ions.left_over(qtot, n_pos, n_neg, pq, nq)
    warn = ('%s and %s cannot neutralise a charge of %g: %g is left' % (cation, anion, qtot, left)) if abs(left) > 1e-3 else ''
    return '%s (the total charge was %g)' % (what, qtot), warn
