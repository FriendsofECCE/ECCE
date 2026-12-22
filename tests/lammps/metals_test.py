#!/usr/bin/env python3
"""LAMMPS' potentials for metals and semiconductors (#1481): the decks, their
refusals, the Input Checker's rules, the list against the files of an
installed LAMMPS, and with the real program lattice constants and cohesive
energies against the numbers of the potentials' sources, and a short NPT run.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from reaxff_test import FOLDER, job, verify           # noqa: E402
from systems import PARSERS, REPO, Checker, deck, thermo      # noqa: E402
sys.path.insert(0, str(PARSERS))
import lammps_metals                                  # noqa: E402
import lammps_reaxff                                  # noqa: E402

check = Checker()
MD, MIN = 'Molecular Dynamics', 'Geometry'
FCC = [(0, 0, 0), (0, .5, .5), (.5, 0, .5), (.5, .5, 0)]
SITES = {'fcc': FCC, 'bcc': [(0, 0, 0), (.5, .5, .5)],
         'dia': FCC + [(x + .25, y + .25, z + .25) for x, y, z in FCC]}

# (theory, file, elements, lattice, a / A, cohesive energy / eV per atom, where
# the two numbers are given). "file": the potential file itself says so.
# "NIST": computed or stated on the potential's page in the NIST Interatomic
# Potentials Repository, www.ctcms.nist.gov/potentials; the paper's own table was
# not seen. Si.tersoff is Si(B) of PRB 37, 6991, not Si(C) of PRB 38, 9902 (5.432 A).
# Al_zhou.eam.alloy is not here: it gives 4.082 A, its own header says 4.041.
# The cell starts 1 % too large.
VALUES = [
    ('EAM', 'Cu_mishin1.eam.alloy', ['Cu'], 'fcc', 3.615, 3.54, 'Mishin 2001, PRB 63, 224106, table III'),
    ('EAM', '*_u3.eam', ['Cu'], 'fcc', 3.615, 3.54, 'a: file; both: NIST, computed, for Foiles 1986, PRB 33, 7983'),
    ('EAM', 'Al_mm.eam.fs', ['Al'], 'fcc', 4.04527, None, 'a: file'),
    ('EAM', 'Fe_mm.eam.fs', ['Fe'], 'bcc', 2.855324, 4.122, 'both: NIST, note on Fe 2 of Mendelev 2003, Phil. Mag. 83, 3977'),
    ('MEAM', 'library.meam', ['Cu'], 'fcc', 3.62, 3.54, 'file, alat and esub'),
    ('MEAM', 'library.meam', ['Al'], 'fcc', 4.05, 3.58, 'file, alat and esub'),
    ('MEAM', 'library.meam', ['Si'], 'dia', 5.431, 4.63, 'file, alat and esub'),
    ('MEAM', 'library.meam', ['Fe'], 'bcc', 2.8665, 4.29, 'file, alat and esub'),
    ('Tersoff', 'Si.tersoff', ['Si'], 'dia', 5.4312, 4.6304, 'NIST, computed, for Tersoff 1988, PRB 37, 6991'),
    ('Tersoff', 'SiC_Erhart-Albe.tersoff', ['Si', 'C'], 'dia', 4.359, 6.34, 'Erhart 2005, PRB 71, 035211, table XII'),
    ('StillingerWeber', 'Si.sw', ['Si'], 'dia', 5.431, 4.3366, 'file: 2 epsilon, bond 2^(1/6) sigma'),
]


def crystal(elements, lattice, a, times=1):
    atoms = []
    for n in range(times ** 3):
        shift = (n % times, n // times % times, n // times ** 2)
        for k, site in enumerate(SITES[lattice]):
            atoms.append((elements[k // 4 % len(elements)], [(s + d) * a for s, d in zip(site, shift)]))
    return atoms, [[a * times if i == j else 0.0 for j in range(3)] for i in range(3)]


def choice(name):
    styles = [s for t in lammps_metals.STYLES.values() for s in t]
    return lammps_metals.label(lammps_reaxff.known(styles)[name])


def decks(top):
    atoms, cell = crystal(['Cu'], 'fcc', 3.615, 2)
    alloy = [('Ni' if i % 4 == 0 else s, r) for i, (s, r) in enumerate(atoms)]
    text, err = deck(top / 'npt', atoms, cell, MD, theory='EAM', Potential=choice('Cu_mishin1.eam.alloy'),
                     Ensemble='NPT', CellShape='triclinic', Steps=100, Units='real', TimeStep=2)
    for line in ('units metal', 'pair_style eam/alloy', 'pair_coeff * * Cu_mishin1.eam.alloy Cu', 'timestep 0.002',
                 'fix integrate all npt temp 300 300 0.1 tri 1 1 1'):
        check(text and '\n' + line + '\n' in text, 'the deck has: ' + line, err or text[:1500])
    check('kspace' not in text and 'ecce-file' not in text and 'Mishin' in text, 'the source is named, the file not copied')
    out = verify(top, text, 32)
    check('BAD' not in out and 'UNSURE' not in out, 'the checker accepts the deck', out)
    for what, bad, words in (
            ('missing units', text.replace('units metal', 'units lj'), 'needs units metal'),
            ('a pair_coeff with an element too many', text.replace('alloy Cu\n', 'alloy Cu Cu\n'), 'names 2 elements for 1'),
            ('a long time step', text.replace('timestep 0.002', 'timestep 0.01'), '10 fs is long')):
        check(words in verify(top, bad, 32), 'the checker finds ' + what, verify(top, bad, 32))
    mixed, err = deck(top / 'mix', alloy, cell, MD, theory='EAM', Potential=choice('*_u3.eam'))
    check(mixed and '\npair_coeff 1 1 Ni_u3.eam\npair_coeff 2 2 Cu_u3.eam\n' in mixed, 'an alloy of single-element files', err)
    sic, cube = crystal(['Si', 'C'], 'dia', 4.36)
    meam, err = deck(top / 'meam', sic[::-1], cube, MIN, theory='MEAM', Potential=choice('SiC.meam'), RelaxCell=1)
    check(meam and '\npair_coeff * * library.meam Si C SiC.meam C Si\n' in meam and 'fix cell all box/relax iso 0' in meam,
          'MEAM: the order of the parameter file, then that of the atom types', err)
    out = verify(top, meam, 8)
    check('BAD' not in out, 'the checker accepts the MEAM deck', out)

    # A made-up Stillinger-Weber file without the entries that mix two elements.
    own = top / 'my file.sw'
    own.write_text('# made up, UNITS: metal\n' + ''.join('%s %s %s 2 2 1.8 20 1.2 -0.3 7 0.6 4 0 0\n' % (e, e, e) for e in ('Si', 'C')))
    good, err = deck(top / 'own', crystal(['Si'], 'dia', 5.43)[0], cube, MD, theory='StillingerWeber',
                     Potential=lammps_reaxff.OWN, PotentialFile=own)
    check(good and '# ecce-file begin my_file.sw\n' + own.read_text() + '# ecce-file end' in good, 'the user\'s file is in the deck', err)
    cut = top / 'cut.eam.alloy'
    cut.write_text('a\nb\nc\n1 Cu\n500 0.1 500 0.01 5.0\n29 63.5 3.6 fcc\n1.0 2.0\n')
    mine = dict(Potential=lammps_reaxff.OWN)
    for what, atoms2, settings, words in (
            ('no potential chosen', atoms, dict(theory='EAM'), 'those with Cu: *_u3.eam, AlCu.eam.alloy'),
            ('an element the file lacks', alloy, dict(theory='EAM', Potential=choice('Cu_zhou.eam.alloy')), 'has no parameters for Ni'),
            ('the potential of another theory', atoms, dict(theory='MEAM', Potential=choice('Cu_zhou.eam.alloy')), 'choose the'),
            ('two elements from the MEAM library alone', alloy, dict(theory='MEAM', Potential=choice('library.meam')), 'one element at a time'),
            ('an own file without the mixed entries', sic, dict(mine, theory='StillingerWeber', PotentialFile=own), 'has no entry for Si-Si-C'),
            ('an own file cut short', atoms, dict(mine, theory='EAM', PotentialFile=cut), 'cut short'),
            ('an own file of another kind', atoms, dict(mine, theory='MEAM', PotentialFile=own), 'not a MEAM library')):
        text2, err = deck(top / re.sub(r'\W', '_', what), atoms2, cell, MD, **settings)
        check(text2 is None and words in err, 'refused: ' + what, err or text2)


def runs(top):
    for n, (theory, name, elements, lattice, a, energy, source) in enumerate(VALUES):
        atoms, cell = crystal(elements, lattice, 1.01 * a, 2)
        text, err = deck(top / ('d%d' % n), atoms, cell, MIN, theory=theory, Potential=choice(name), RelaxCell=1, ThermoEvery=10)
        rc, log = job(top / ('r%d' % n), text or '')
        rows = thermo(log)
        if not check(rc == 0 and rows, 'runs: %s %s' % (name, '-'.join(elements)), err or log[-1500:]):
            continue
        got, e = rows[-1]['Lx'] / 2, -rows[-1]['PotEng'] / len(atoms)
        check(abs(got - a) < 0.005 and (energy is None or abs(e - energy) < 0.01) and abs(rows[-1]['Press']) < 50,
              '%s: a %.4f A, %.4f eV (%s: %g, %s)' % (name, got, e, source, a, energy), rows[-1])
    # The user's own files, two of them, through the job step.
    folder = top / 'mine'
    folder.mkdir()
    library = (FOLDER / 'library.meam').read_text(encoding='latin-1')
    rows = re.findall(r"(?m)^'(?:Si|C)'(?:.*\n){3}", library)
    (folder / 'lib.meam').write_text('# UNITS: metal\n' + rows[0] + next(r for r in rows if r.startswith("'C'")))
    shutil.copy(str(FOLDER / 'SiC.meam'), str(folder / 'pairs'))
    atoms, cell = crystal(['Si', 'C'], 'dia', 4.36, 2)
    out = []
    for n, settings in enumerate((dict(Potential=choice('SiC.meam')),
                                  dict(Potential=lammps_reaxff.OWN, PotentialFile=folder / 'lib.meam',
                                       MeamParameterFile=folder / 'pairs'))):
        text, err = deck(top / ('s%d' % n), atoms, cell, MIN, theory='MEAM', **settings)
        rc, log = job(top / ('sic%d' % n), text or '')
        out.append(thermo(log)[-1]['PotEng'] if rc == 0 and thermo(log) else err or log[-900:])
    check(out[0] == out[1], 'the user\'s MEAM library and parameter file give what LAMMPS\' own give', out)

    atoms, cell = crystal(['Cu'], 'fcc', 3.615, 5)
    text, err = deck(top / 'dyn', atoms, cell, MD, theory='EAM', Potential=choice('Cu_mishin1.eam.alloy'),
                     Ensemble='NPT', Steps=2000, TimeStep=2, FrameEvery=200)
    rc, log = job(top / 'nptrun', text)
    rows = thermo(log)
    late = rows[len(rows) // 2:]
    a = sum(r['Lx'] for r in late) / len(late) / 5 if late else 0
    t = sum(r['Temp'] for r in late) / len(late) if late else 0
    check(rc == 0 and abs(t - 300) < 25 and 3.620 < a < 3.645, '500 Cu atoms, 4 ps NPT: %.0f K, a %.4f A' % (t, a), log[-900:])
    check((top / 'nptrun/ecce-parse-traj.txt').exists(), 'the trajectory is there')


def main():
    top = Path(tempfile.mkdtemp(prefix='lammps-metals-'))
    try:
        decks(top)
        if FOLDER.is_dir():
            proc = subprocess.run([sys.executable, str(REPO / 'tools/packs/lammps_potentials.py'), str(FOLDER)],
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
            check(proc.returncode == 0, 'the lists agree with the files of ' + str(FOLDER), proc.stdout)
        if shutil.which('lmp') and FOLDER.is_dir():
            runs(top)
        else:
            print('note  no lmp or no potentials: no run')
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
