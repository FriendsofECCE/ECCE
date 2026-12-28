#!/usr/bin/env python3
"""Verify and Launch on a computer without GROMACS (#371): gromacs.launchpp and
gmx_check.py, with no gmx on PATH and none of GROMACS's files.

Every check has an input that must warn and one that must not; the stored
examples must give no false one.
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PARSERS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')
EXAMPLES = REPO / 'data/client/examples'
HERE = "GROMACS's own check (grompp) runs on the compute machine, before the job."
bad = 0


def check(ok, what, more=''):
    global bad
    bad += not ok
    print(('ok    ' if ok else 'FAIL  ') + what + ('' if ok else ': ' + more))


SPCE = '''[ defaults ]
1 2 yes 0.5 0.8333
[ atomtypes ]
OW 8 15.9994 0 A 0.316 0.65
HW 1 1.008 0 A 0 0
C 6 12.011 0 A 0.35 0.3
NA 11 22.99 0 A 0.33 0.01
'''
WATER = '''[ moleculetype ]
SOL 2
[ atoms ]
1 OW 1 SOL OW 1 -0.8 16
2 HW 1 SOL HW1 1 0.4 1.008
3 HW 1 SOL HW2 1 0.4 1.008
[ settles ]
1 1 0.1 0.163
'''
ION = '[ moleculetype ]\nNA 1\n[ atoms ]\n1 NA 1 NA NA 1 1.0 22.99\n'


def ring(name, atoms, extra=''):
    """A chain of carbons 0.15 nm apart along x whose last atom is bonded to the first."""
    n = len(atoms)
    return ('[ moleculetype ]\n%s 3\n[ atoms ]\n' % name +
            ''.join('%d C 1 %s %s %d 0.0 %s\n' % (i + 1, name, a, i + 1, 1.008 if a[0] == 'H' else 12.011)
                    for i, a in enumerate(atoms)) +
            '[ bonds ]\n' + ''.join('%d %d 1\n' % (i, i + 1) for i in range(1, n)) + extra)


def gro(rows, box, moving=False):
    text = 'test\n%d\n' % len(rows)
    for i, (number, residue, atom, x, y, z) in enumerate(rows):
        text += '%5d%-5s%5s%5d%8.3f%8.3f%8.3f' % (number, residue, atom, i + 1, x, y, z)
        text += ('%8.4f' * 3 % (0.1, 0.1, 0.1) if moving else '') + '\n'
    return text + ' '.join('%.5f' % b for b in box) + '\n'


def water(n, start=1, step=0.31):
    rows = []
    for i in range(n):
        x, y, z = (i % 5) * step, (i // 5 % 5) * step, (i // 25) * step
        rows += [(start + i, 'SOL', 'OW', x, y, z), (start + i, 'SOL', 'HW1', x + .1, y, z),
                 (start + i, 'SOL', 'HW2', x, y + .1, z)]
    return rows


class Case:
    def __init__(self, folder):
        self.folder, self.tools = folder, folder / 'parsers'
        shutil.copytree(PARSERS, self.tools, ignore=shutil.ignore_patterns('__pycache__'))
        # This computer may have GROMACS: hide its force fields too.
        for name in ('gmx_beads.py', 'gromacs.mkndx'):
            f = self.tools / name
            f.write_text(f.read_text().replace('/usr/share/gromacs/top', '/nonexistent'))
        # ... and the copies that come with ECCE.
        f = self.tools / 'md_forcefield.py'
        text, shipped = f.read_text(), "'data/gromacs-top', 'third_party/gromacs-top'"
        assert shipped in text, 'md_forcefield.py no longer names its shipped folders this way'
        f.write_text(text.replace(shipped, "'nonexistent',"))
        (folder / 'empty').mkdir()
        self.env = {k: v for k, v in os.environ.items() if k not in ('GMXLIB', 'GMXDATA')}
        self.env['PATH'] = str(folder / 'empty')

    def run(self, files, args=('-c', 'gromacs.mdp')):
        work = Path(tempfile.mkdtemp(dir=self.folder))
        for name, text in files.items():
            if isinstance(text, Path):
                shutil.copy(text, work / name)
            else:
                (work / name).write_text(text)
        p = subprocess.run([sys.executable, str(self.tools / 'gromacs.launchpp'), *args], cwd=work, env=self.env,
                           capture_output=True)
        return p.returncode, p.stdout.decode() + p.stderr.decode()


BASE = dict(integrator='md', dt='0.002', nsteps='1000', nstenergy='100', nstcalcenergy='100', coulombtype='PME',
            rcoulomb='0.7', rvdw='0.7', tcoupl='v-rescale', tc_grps='System', tau_t='0.1', ref_t='300',
            gen_vel='yes', gen_temp='300', pcoupl='no', constraints='h-bonds')
NPT = dict(pcoupl='C-rescale', tau_p='2', ref_p='1.0', compressibility='4.5e-5')


def mdp(extra='', **change):
    lines = dict(BASE, **change)
    return ''.join('%s = %s\n' % (k, v) for k, v in lines.items() if v is not None) + extra


def main():
    with tempfile.TemporaryDirectory(prefix='gmxcheck.') as tmp:
        case = Case(Path(tmp))
        top = SPCE + WATER + '[ system ]\ntest\n[ molecules ]\nSOL 125\n'
        box = gro(water(125), (1.6, 1.6, 1.6))
        good = {'gromacs.mdp': mdp(), 'topol.top': top, 'conf.gro': box}

        def pair(what, sentence, wrong, right=None):
            """wrong and right: files that replace those of the good run."""
            _, out = case.run({**good, **wrong})
            check(sentence in out, what + ' is said', out)
            _, out = case.run({**good, **(right or {})})
            check('found nothing wrong' in out, what + ' is not said when all is well', out)

        code, out = case.run(good)
        check(code == 0 and out == 'The checks found nothing wrong.\n\n' + HERE + '\n', 'Verify of a good run', out)
        param = {'params': 'inputFile: gromacs.mdp\n'}
        code, out = case.run({**good, **param}, ('-p', 'params'))
        check(code == 0 and 'ECCE-REMOTE-CHECK' in out and 'WARNING' not in out, 'Launch of a good run', out)
        code, out = case.run({**good, **param, 'gromacs.mdp': mdp(rcoulomb='0.9', rvdw='0.9')}, ('-p', 'params'))
        check(code == 0 and 'ECCE-REMOTE-CHECK' in out and 'ECCE-LAUNCH-WARNING\nECCE found this' in out and
              'longer than half' in out, 'Launch warns of the same and does not stop', out)

        # The settings among themselves
        pair('an unknown integrator', 'no integrator named verlet', {'gromacs.mdp': mdp(integrator='verlet')})
        pair('two different cutoffs', 'must be the same', {'gromacs.mdp': mdp(rvdw='0.75')},
             {'gromacs.mdp': mdp(rvdw='0.6')})
        pair('the interval of the energies', 'multiple of nstcalcenergy', {'gromacs.mdp': mdp(nstenergy='150')},
             {'gromacs.mdp': mdp(nstenergy='300')})
        pair('no steps', 'has 0 steps', {'gromacs.mdp': mdp(nsteps='0')},
             {'gromacs.mdp': 'integrator=steep\nnsteps=0\nrcoulomb=0.7\nrvdw=0.7\n'})
        pair('a coupling value too few', '1 group but 2 temperatures', {'gromacs.mdp': mdp(ref_t='300 300')})
        pair('a short Nosé-Hoover time', 'at least 0.04 ps', {'gromacs.mdp': mdp(tcoupl='nose-hoover', tau_t='0.01')},
             {'gromacs.mdp': mdp(tcoupl='nose-hoover', tau_t='0.5')})
        # #1483: the run control has no barostat alone, and a ramp ends after it starts.
        pair('a barostat without a thermostat', 'Pressure coupling needs temperature coupling',
             {'gromacs.mdp': mdp(tcoupl='no', **NPT)}, {'gromacs.mdp': mdp(**NPT)})
        anneal = dict(annealing='single', annealing_npoints='2', annealing_temp='300 350')
        pair('an annealing that starts after it ends', 'The annealing starts after it ends',
             {'gromacs.mdp': mdp(annealing_time='50 20', **anneal)},
             {'gromacs.mdp': mdp(annealing_time='20 50', **anneal)})
        pair('pressures per direction', 'needs 2 pressures', {'gromacs.mdp': mdp(pcoupltype='semiisotropic', **NPT)},
             {'gromacs.mdp': mdp(pcoupltype='semiisotropic', **dict(NPT, ref_p='1 1', compressibility='4e-5 4e-5'))})
        pair('a short pressure time', 'every 100 steps: use at least 4 ps', {'gromacs.mdp': mdp(nstpcouple='100', **NPT)},
             {'gromacs.mdp': mdp(nstpcouple='10', **NPT)})
        pair('continuing with new velocities', 'choose one of the two', {'gromacs.mdp': mdp(continuation='yes')})
        pair('continuing without an earlier run', 'has no velocities',
             {'gromacs.mdp': mdp(continuation='yes', gen_vel='no')},
             {'gromacs.mdp': mdp(continuation='yes', gen_vel='no'),
              'conf.gro': gro(water(125), (1.6, 1.6, 1.6), True)})

        # Box and groups
        pair('a cutoff beyond half the box', '(0.9 nm) is longer than half the shortest side of the box (0.80 nm)',
             {'gromacs.mdp': mdp(rcoulomb='0.9', rvdw='0.9')},
             {'gromacs.mdp': mdp(rcoulomb='0.9', rvdw='0.9'), 'conf.gro': gro(water(125), (1.9, 1.9, 1.9))})
        pair('a missing box', 'has no box', {'conf.gro': gro(water(125), (0, 0, 0))})
        pair('an unknown group', 'group Protein, which is not in the structure', {'gromacs.mdp': mdp(tc_grps='Protein')},
             {'gromacs.mdp': mdp(tc_grps='Water')})
        both = dict(tc_grps='Protein SOL', tau_t='0.1 0.1', ref_t='300 300')
        ndx = '[ Protein ]\n1 2 3\n[ SOL ]\n' + ' '.join(str(i) for i in range(4, 376)) + '\n'
        pair('a group that is not in the index file', 'group SOL, which is not in the index file',
             {'gromacs.mdp': mdp(**both), 'my.ndx': '[ Protein ]\n1 2 3\n'},
             {'gromacs.mdp': mdp(**both), 'my.ndx': ndx})
        pair('atoms without a thermostat', '1 of the 375 atoms are in no temperature',
             {'gromacs.mdp': mdp(**both), 'my.ndx': ndx.replace(' 375', '')},
             {'gromacs.mdp': mdp(**both), 'my.ndx': ndx})
        pair('a residue name that is not there', 'group A asks for residue name XYZ',
             {'gromacs.mdp': mdp('; ecce-group A = XYZ\n')}, {'gromacs.mdp': mdp('; ecce-group A = SOL\n')})

        # Topology against structure
        pair('another number of atoms', '375 atoms and the starting structure 372',
             {'conf.gro': gro(water(124), (1.6, 1.6, 1.6))})
        ion = SPCE + WATER + ION + '[ system ]\ntest\n[ molecules ]\nSOL 124\nNA %d\n'
        charged = gro(water(124) + [(125, 'NA', 'NA', 1.4, 1.4, 1.5)], (1.6, 1.6, 1.6))
        pair('a net charge', 'net charge of +1 e', {'topol.top': ion % 1, 'conf.gro': charged})
        inc = SPCE + '#include "%s"\n[ system ]\ntest\n[ molecules ]\nSOL 125\n'
        pair('a missing include', 'includes the file water.itp', {'topol.top': inc % 'water.itp'},
             {'topol.top': inc % 'water.itp', 'water.itp': WATER})
        pair('a missing force field folder', 'includes the file min.ff/w.itp', {'topol.top': inc % 'min.ff/w.itp'},
             {'topol.top': inc % 'min.ff/w.itp', 'min.ff__SLASH__w.itp': WATER})
        # GROMACS's own force field is not here and that is no error.
        pair('an own force field on the compute machine', 'not attached', {'topol.top': inc % 'mine.ff/spce.itp'},
             {'topol.top': inc % 'amber99sb-ildn.ff/spce.itp'})
        held = WATER + '[ position_restraints ]\n1 1 1000 1000 1000\n'
        whole = SPCE + '%s[ system ]\ntest\n[ molecules ]\nSOL 125\n' % held
        pair('restraints under pressure', 'refcoord-scaling = com', {'topol.top': whole, 'gromacs.mdp': mdp(**NPT)},
             {'topol.top': whole, 'gromacs.mdp': mdp(refcoord_scaling='com', **NPT)})
        rows = [(1, 'MOL', a, .1 + .1 * i, .5, .5) for i, a in enumerate(('C1', 'H1'))]
        light = {'topol.top': SPCE + ring('MOL', ('C1', 'H1')) + '[ system ]\nt\n[ molecules ]\nMOL 1\n',
                 'conf.gro': gro(rows, (3, 3, 3))}
        pair('a time step too long for hydrogen', 'at most 0.001 ps, or constrain',
             {**light, 'gromacs.mdp': mdp(constraints='none')}, light)

        # The kind of system (#1488)
        pair('periodic molecules for a liquid', 'take the tick off', {'gromacs.mdp': mdp(periodic_molecules='yes')})
        pair("a mineral's compressibility for a liquid", 'that of a mineral',
             {'gromacs.mdp': mdp(**dict(NPT, compressibility='2e-6'))}, {'gromacs.mdp': mdp(**NPT)})
        names = ['C%d' % i for i in range(20)]
        rows = [(1, 'POL', a, .15 * i, 1.5, 1.5) for i, a in enumerate(names)]
        chain = {'topol.top': SPCE + ring('POL', names, '20 1 1\n') + '[ system ]\nt\n[ molecules ]\nPOL 1\n',
                 'conf.gro': gro(rows, (3, 3, 3))}
        stiff = dict(NPT, compressibility='2e-6')
        pair('an endless chain without periodic molecules', 'tick Periodic molecules',
             {**chain, 'gromacs.mdp': mdp()}, {**chain, 'gromacs.mdp': mdp(periodic_molecules='yes', **stiff)})
        pair("water's compressibility for an endless chain", 'is that of water',
             {**chain, 'gromacs.mdp': mdp(periodic_molecules='yes', **NPT)},
             {**chain, 'gromacs.mdp': mdp(periodic_molecules='yes', **stiff)})
        rows = [(1, 'CLAY', a, .3 * i, 1, 1) for i, a in enumerate(('Si1', 'O1', 'Al1', 'O2'))]
        clay = {'topol.top': SPCE + ring('CLAY', ('Si1', 'O1', 'Al1', 'O2')).split('[ bonds ]')[0] +
                '[ system ]\nt\n[ molecules ]\nCLAY 1\n', 'conf.gro': gro(rows, (3, 3, 3)),
                'gromacs.mdp': mdp(periodic_molecules='yes', **stiff)}
        check('nothing wrong' in case.run(clay)[1], 'a mineral keeps its tick and its compressibility', case.run(clay)[1])

        # The pull: two waters 0.31 nm apart, in a box of 3 nm
        def pull(**c):
            d = dict(pull='yes', pull_ngroups='2', pull_ncoords='1', pull_group1_name='A', pull_group2_name='B',
                     pull_coord1_geometry='distance', pull_coord1_groups='1 2', pull_coord1_start='yes',
                     pull_coord1_rate='0.01', pull_coord1_k='1000', nsteps='50000')
            return {'gromacs.mdp': mdp(**dict(d, **c)), 'topol.top': top.replace('SOL 125', 'SOL 2'),
                    'conf.gro': gro(water(2), (3, 3, 3)), 'g.ndx': '[ System ]\n1 2 3 4 5 6\n[ A ]\n1 2 3\n[ B ]\n4 5 6\n'}
        pair('a pull beyond half the box', 'from 0.31 to 1.31 nm, but the distance cannot pass half the box (1.18 nm)',
             {**pull(), 'conf.gro': gro(water(2), (2.4, 2.4, 2.4))}, pull())
        pair('an umbrella window beyond half the box', 'pull distance of 2.00 nm is more than half',
             pull(pull_coord1_start='no', pull_coord1_init='2.0', pull_coord1_rate='0'),
             pull(pull_coord1_start='no', pull_coord1_init='1.2', pull_coord1_rate='0'))
        # The spring is at start + rate * clock, whatever the run before it did.
        short = dict(nsteps='1000')
        pair('a spring ahead by the clock before it', 'starts at 0.51 nm, but the distance is 0.31 nm now',
             pull(tinit='20', **short), pull(tinit='0', **short))
        pair('init-step counts for the clock too', 'starts at 0.51 nm', pull(init_step='10000', **short), pull(**short))
        pair('the end of a pull that starts late', 'from 0.81 to 1.31 nm',
             {**pull(tinit='50', nsteps='25000'), 'conf.gro': gro(water(2), (2.4, 2.4, 2.4))},
             {**pull(nsteps='25000'), 'conf.gro': gro(water(2), (2.4, 2.4, 2.4))})
        far = dict(pull_coord1_start='no', pull_coord1_init='0.5', **short)
        pair('a given start away from the distance', 'starts at 0.50 nm',
             pull(**far), pull(**{**far, 'pull_coord1_init': '0.33'}))
        _, out = case.run({**good, **pull(tinit='10', continuation='yes', gen_vel='no', **{**far, 'pull_coord1_init': '0.4'})})
        check('spring of the pull' not in out, 'a pull that goes on keeps its spring', out)
        pair('a window drawn to its distance', 'spring of the pull', pull(**far), pull(**{**far, 'pull_coord1_rate': '0'}))
        # Only the pulled direction counts, so a long z is enough.
        long = {**pull(pull_coord1_dim='N N Y', nsteps='100000'), 'conf.gro': gro(water(2), (3, 3, 8))}
        pair('the length of the box across the pull', 'cannot pass half',
             {**long, 'conf.gro': gro(water(2), (8, 8, 3))}, long)

        # The water of GROMACS's own library, in a group by molecule (a pull).
        away = {'topol.top': inc % 'amber99sb-ildn.ff/spce.itp',
                'gromacs.mdp': mdp('; ecce-group W = mol:SOL\n')}
        code, out = case.run({**good, **away, **param}, ('-p', 'params'))
        check(code == 0 and 'WARNING' not in out, "a group by molecule does not stop Launch without GROMACS's files", out)

        # Prepare
        atom = 'ATOM  %5d  CA  GLY A%4d    %8.3f%8.3f%8.3f  1.00  0.00           C\n'
        pdb = atom % (1, 1, 0, 0, 0) + atom % (2, 2, 30, 0, 0)
        recipe = 'SOURCE=protein\nFF=amber99sb-ildn\nWATER=tip3p\nBOX=dodecahedron\nDIST=1\nSIZE=%s\n'
        for what, size, said in (('a box shorter than the structure', '2.5 4 4', 'longer than the box along x'),
                                 ('a box too small for the ions', '4 1.8 4', 'only 1.80 nm'),
                                 ('a box that fits', '4 4 4', 'found nothing wrong'),
                                 ('a box from a distance', '', 'found nothing wrong')):
            _, out = case.run({'gromacs.gmxprep': recipe % size, 'in.pdb': pdb}, ('-c', 'gromacs.gmxprep'))
            check(said in out and 'pdb2gmx) runs on the compute machine' in out, 'Prepare: ' + what, out)
        _, out = case.run({'gromacs.gmxprep': recipe % ''}, ('-c', 'gromacs.gmxprep'))
        check('it is not here' in out, 'Prepare: no structure', out)
        _, out = case.run({'gromacs.mdp': mdp()})
        check('GROMACS needs the topology' in out and 'Inputs tab' in out, 'no topology and no structure', out)

        # Trp-cage as gmx 2025 makes it: 59.9 nm³, 1877 waters before the ions, charge +1
        cage = EXAMPLES / 'computational/gromacs/gromacs-trpcage/1-prepare/1l2y.pdb'
        _, out = case.run({'gromacs.gmxprep': 'FF=amber99sb-ildn\nWATER=tip3p\nBOX=dodecahedron\nDIST=1\nCONC=0.15\n',
                           'in.pdb': cage}, ('-c', 'gromacs.gmxprep'))
        check('a box of 4.4 nm (dodecahedron) with 1900 water molecules, 5 positive and 6 negative ions, 5900 atoms' in out
              and 'about +1 e' in out, 'Verify says how large the prepared system will be', out)

        # The stored examples: no warning
        runs = []
        for folder in sorted((EXAMPLES / 'genchem/gases-liquids-solids').glob('gromacs-*/1-dynamics')):
            first = folder / 'start.gro'
            files = {f.name: f for f in folder.glob('*.itp')}
            files.update({'topol.top': folder / 'topol.top', 'gromacs.mdp': folder / 'prod.mdp',
                          'conf.gro': first if first.exists() else folder / 'confout.gro'})
            runs.append((folder.parent.name, files, 'gromacs.mdp'))
        cage = EXAMPLES / 'computational/gromacs/gromacs-trpcage'
        first = cage / '1-prepare'
        runs.append(('trpcage prepare', {'gromacs.gmxprep': first / 'prepare.recipe', 'in.pdb': first / '1l2y.pdb'},
                     'gromacs.gmxprep'))
        start = first / 'ecceSession_ecceMdPrepare.gro'
        for name in ('2-optimize', '3-equilibrate', '4-dynamics'):
            files = {'topol.top': first / 'ecceSession.gmxtop', 'posre.itp': first / 'posre.itp', 'conf.gro': start,
                     'gromacs.mdp': next((cage / name).glob('*.mdp'))}
            runs.append(('trpcage ' + name, files, 'gromacs.mdp'))
            start = cage / name / 'confout.gro'
        for name, files, deck in runs:
            _, out = case.run(files, ('-c', deck))
            # Stored without its velocities, the start of a continued run gets
            # that one warning, which is right: run again it starts at rest.
            told = [l for l in out.splitlines() if l.startswith('- ')]
            still = 'start.gro' in str(files['conf.gro']) if deck.endswith('.mdp') else False
            check([l for l in told if not (still and 'has no velocities' in l)] == [] and
                  len(told) == int(still), 'example ' + name, out)
        print('%d stored examples' % len(runs))
        check(len(runs) >= 15, 'the examples are there')
    print('%d failed' % bad)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
