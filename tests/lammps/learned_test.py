#!/usr/bin/env python3
"""Machine-learned potentials in LAMMPS (#1177): SNAP and ACE decks, a MACE
model as input only, the refusals, and the job's check of the pair style.

SNAP energies are compared with snap_oracle.py, which reads the same files and
follows the published definition.  A LAMMPS without ML-SNAP (Debian's) cannot
run them; then the energies LAMMPS (22 Jul 2025, conda-forge) gave for these
decks are taken from RAN.  MACE was NOT run: no LAMMPS with it was at hand.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from reaxff_test import job                      # noqa: E402
from systems import PARSERS, Checker, deck, thermo      # noqa: E402
sys.path.insert(0, str(PARSERS))
import lammps_metals                             # noqa: E402
import lammps_reaxff                             # noqa: E402
import snap_oracle                               # noqa: E402

check = Checker()
FOLDER = Path('/usr/share/lammps/potentials')
MD, MIN, ML = 'Molecular Dynamics', 'Geometry', 'MachineLearned'
KNOWN = lammps_reaxff.known(lammps_metals.STYLES[ML])
Z = {'Mo': 42, 'W': 74, 'Be': 4, 'Ta': 73, 'Cu': 29}
# Small crystals with every atom off its site, so that no term is zero by symmetry.
CELLS = {
    'Mo': ([('Mo', [0.10, 0.00, -0.05]), ('Mo', [1.65, 1.50, 1.62])], 3.17),
    'WBe': ([('Be', [0.10, 0.00, -0.05]), ('W', [1.65, 1.50, 1.62])], 3.00),
    'Ta': ([('Ta', [0.10, 0.00, -0.05]), ('Ta', [1.70, 1.60, 1.72])], 3.32),
    'Cu': ([('Cu', [0.05, 0, 0]), ('Cu', [1.81, 1.84, 0]), ('Cu', [1.81, 0, 1.78]), ('Cu', [0, 1.81, 1.81])], 3.62),
}
USED = {'Mo': 'Mo_Chen_PRM2017.snapcoeff', 'WBe': 'WBe_Wood_PRB2019.snapcoeff', 'Ta': 'Ta06A.snapcoeff',
        'Cu': 'Cu-PBE-core-rep.ace'}
# The first energy (eV) of each deck, LAMMPS 22 Jul 2025.  ACE has no second reading here.
RAN = {'Mo': -44.76948441, 'WBe': -11.78486837, 'Ta': -23.59473204, 'Cu': -14.78137966}


def cube(a):
    return [[a, 0, 0], [0, a, 0], [0, 0, a]]


def made(folder, name, runtype=MIN, **more):
    atoms, a = CELLS[name]
    return deck(folder, atoms, cube(a), runtype, theory=ML,
                **dict(dict(Potential=lammps_metals.label(KNOWN[USED[name]])), **more))


def main():
    top = Path(tempfile.mkdtemp(prefix='lammps-learned-'))
    keep = Path(sys.argv[1]) if len(sys.argv) > 1 else None       # the decks, to run them elsewhere
    own = lammps_reaxff.OWN
    try:
        texts = {}
        for name in CELLS:
            texts[name], err = made(top / name, name)
            check(texts[name], 'a deck for ' + USED[name], err)
            if keep:
                (keep / (name + '.lmpin')).write_text(texts[name])
        check('\nunits metal\n' in texts['Mo'] and '\npair_style snap\n' in texts['Mo'] and
              '\npair_coeff * * Mo_Chen_PRM2017.snapcoeff Mo_Chen_PRM2017.snapparam Mo\n' in texts['Mo'], 'SNAP')
        check('\npair_style hybrid/overlay zbl 4 4.8 snap\n' in texts['WBe'] and
              '\npair_coeff 1 1 zbl 4 4\npair_coeff 1 2 zbl 4 74\npair_coeff 2 2 zbl 74 74\n'
              'pair_coeff * * snap WBe_Wood_PRB2019.snapcoeff WBe_Wood_PRB2019.snapparam Be W\n' in texts['WBe'],
              'SNAP with its ZBL repulsion, the elements in the order of the structure', texts['WBe'][:900])
        check('\npair_style pace\n' in texts['Cu'] and 'pair_coeff * * Cu-PBE-core-rep.ace Cu\n' in texts['Cu'], 'ACE')

        # Own files travel in the deck; a MACE model is named by its place.
        folder = top / 'my files'
        folder.mkdir()
        ya = folder / 'mine.yace'
        ya.write_text('elements: [Mo, O]\nE0: [0, 0]\n')
        text, err = made(top / 'ya', 'Mo', Potential=own, PotentialFile=ya)
        check(text and '# ecce-file begin mine.yace\nelements: [Mo, O]' in text and 'pair_coeff * * mine.yace Mo' in text, 'an own ACE file', err)
        for a, b in (('unified', 'big-mliap_lammps.pt'), ('mace', 'big-lammps.pt')):
            text, err = made(top / a, 'WBe', MD, Potential=own, PotentialFile='~/my models/' + b)
            want = {'unified': 'pair_style mliap unified %s 0\nread_data lammps.data\npair_coeff * * Be W\n' % b,
                    'mace': 'pair_style mace no_domain_decomposition\nread_data lammps.data\npair_coeff * * %s Be W\n' % b}[a]
            check(text and '# ecce-model %s ~/my models/%s\natom_modify map yes\nnewton on\n' % (b, b) + want in text,
                  'MACE as ' + a + ', input only', err or text[:900])
            texts[a] = text
        snap = folder / 'Mine.snapcoeff'
        if FOLDER.is_dir():
            for name, entry in KNOWN.items():
                check(lammps_metals.read((FOLDER / name).read_text(encoding='latin-1'), name, ML)['elements'] == entry['elements'],
                      'the list agrees with ' + name)
            shutil.copy(str(FOLDER / 'Ta06A.snapcoeff'), str(snap))
            _, err = made(top / 'one', 'Ta', Potential=own, PotentialFile=snap)
            check('Mine.snapparam must be in the same folder' in err, 'refused: SNAP without its second file', err)
            shutil.copy(str(FOLDER / 'Ta06A.snapparam'), str(folder / 'Mine.snapparam'))
            text, err = made(top / 'two', 'Ta', Potential=own, PotentialFile=snap, SnapCore='4.0 4.8')
            check(text and text.count('# ecce-file begin') == 2 and 'zbl 4 4.8 snap' in text and
                  'snap Mine.snapcoeff Mine.snapparam Ta' in text, 'an own SNAP potential', err)
            _, err = made(top / 'core', 'Ta', Potential=own, PotentialFile=snap, SnapCore='4')
            check('two distances' in err, 'refused: half a repulsion', err)
            _, err = made(top / 'other', 'Mo', Potential=own, PotentialFile=snap)
            check('has no parameters for Mo' in err, 'refused: another element', err)
        for what, path, words in (('a raw MACE model', '/x/y.model', 'mace_create_lammps_model'),
                                  ('a MACE model without its folder', 'y.pt', 'the whole path'),
                                  ('an unknown ending', '/x/y.xml', '.snapcoeff (SNAP)')):
            _, err = made(top / re.sub(r'\W', '_', what), 'Mo', Potential=own, PotentialFile=path)
            check(words in err, 'refused: ' + what, err)

        if FOLDER.is_dir():
            for name in ('Mo', 'WBe', 'Ta'):
                atoms, a = CELLS[name]
                entry = KNOWN[USED[name]]
                want = snap_oracle.snap(atoms, cube(a), FOLDER / entry['file'], FOLDER / entry['parameters'])
                if entry.get('zbl'):
                    want += snap_oracle.zbl(atoms, cube(a), Z, *entry['zbl'])
                print('      %s: definition %.6f eV, LAMMPS %s' % (name, want, RAN.get(name)))
                check(name in RAN and abs(want - RAN[name]) < 2e-5 * abs(want), 'the energy of ' + entry['file'], (want, RAN.get(name)))

        if shutil.which('lmp') and FOLDER.is_dir():
            _, log = job(top / 'run', texts['Mo'])
            if 'lacks the pair style snap' in log:
                check('ML-SNAP (LAMMPS from conda-forge has it' in log and 'LAMMPS (' not in log,
                      'a LAMMPS without SNAP is told before the run', log[-900:])
                print('note  this lmp has no SNAP: the run itself was made elsewhere (RAN)')
            else:
                check(abs(thermo(log)[0]['PotEng'] - RAN['Mo']) < 1e-4, 'the run gives the energy', log[-900:])
            _, log = job(top / 'nomodel', texts['mace'])
            check('lacks the pair style mace' in log or 'is not on this machine' in log, 'MACE: what is missing is said', log[-900:])
            # A stand-in that has the style: the model is looked for, and linked.
            lmp = top / 'bin/lmp'
            lmp.parent.mkdir()
            lmp.write_text('#!/bin/sh\n[ "$1" = -h ] && { echo "* Pair styles"; echo; echo "lj/cut   mliap  snap"; echo; exit; }\n'
                           'ls -l > seen; echo quit > lammps.lmpout\n')
            lmp.chmod(0o755)
            old = os.environ['PATH']
            os.environ['PATH'] = '%s:%s' % (lmp.parent, old)
            try:
                _, log = job(top / 'none', texts['unified'].replace('~/my models', str(folder)))
                check('the MACE model %s/big-mliap_lammps.pt is not on this machine' % folder in log, 'a missing model stops the job', log[-900:])
                (folder / 'big-mliap_lammps.pt').write_text('x')
                job(top / 'found', texts['unified'].replace('~/my models', str(folder)))
                seen = top / 'found/seen'
                check(seen.exists() and re.search(r'big-mliap_lammps.pt ->', seen.read_text()), 'a model that is there is linked',
                      sorted(p.name for p in seen.parent.iterdir()))
            finally:
                os.environ['PATH'] = old
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
