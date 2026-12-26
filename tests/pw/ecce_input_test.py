#!/usr/bin/env python3
"""ai.eccepw: the inputs it writes and what it refuses, and ECCE-PW as a code (#1189).

    tests/pw/ecce_input_test.py [--update] [--program ecce-pw [--run]]

Each case's input must equal ecce_golden/<case>.epwin; --update rewrites them
(read the diff). With --program, ecce-pw reads them: stopped after one SCF
iteration, or with --run calculated to the end, with the times printed.
"""
import argparse
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from importlib.machinery import SourceFileLoader
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
PARSERS = REPO / 'scripts/parsers'
PSEUDO = REPO / 'third_party/pseudodojo'
sys.dont_write_bytecode = True
sys.path[:0] = [str(HERE.parent / 'lammps'), str(PARSERS), str(REPO / 'tools/packs')]
from systems import Checker, frag    # noqa: E402
import build_pack                    # noqa: E402
import pw_lattice                # noqa: E402
import eccepw_check                  # noqa: E402

loader = SourceFileLoader('ai_eccepw', str(PARSERS / 'ai.eccepw'))
ai = importlib.util.module_from_spec(importlib.util.spec_from_loader('ai_eccepw', loader))
loader.exec_module(ai)
check = Checker()


def fcc(a):
    return [[0, a / 2, a / 2], [a / 2, 0, a / 2], [a / 2, a / 2, 0]]


def bcc(a):
    return [[-a / 2, a / 2, a / 2], [a / 2, -a / 2, a / 2], [a / 2, a / 2, -a / 2]]


def cube(a):
    return [[a, 0, 0], [0, a, 0], [0, 0, a]]


SI = ([('Si', [0, 0, 0]), ('Si', [1.3665] * 3)], fcc(5.466))
SI_PUSHED = ([('Si', [0, 0, 0]), ('Si', [1.42, 1.3665, 1.3665])], fcc(5.466))
AL = ([('Al', [0, 0, 0])], fcc(4.04))
GRAPHENE = ([('C', [0, 0, 0]), ('C', [0, 1.42, 0])], [[2.4595, 0, 0], [-1.22975, 2.13, 0], [0, 0, 8]])
GRAPHITE = ([('C', [0, 0, 1.675]), ('C', [0, 0, 5.025]), ('C', [0, 1.42, 1.675]), ('C', [1.23, 0.71, 5.025])],
            [[2.4595, 0, 0], [-1.22975, 2.13, 0], [0, 0, 6.7]])
D3 = {'Theory.PW.Dispersion': 'Grimme D3 (Becke-Johnson damping)'}
H2 = ([('H', [0, 0, 0]), ('H', [0, 0, 0.75])], cube(6.0))
MONOCLINIC = (SI[0], [[5, 0, 0], [0.7, 5, 0], [0.4, 0, 6]])
METAL = {'Theory.PW.Occupations': 'Smearing (metal)'}
BANDS = {'Runtype.ECCEPW.Bands': 1}
CASES = {
    'si-energy': (SI, 'Energy', {}),
    'si-vib': (SI, 'Vibration', {}),
    'si-bands': (SI, 'Energy', dict(BANDS, **{'Runtype.ECCEPW.BandSteps': 10})),
    'si-dos': (SI, 'Energy', {'Runtype.ECCEPW.Dos': 1, 'Runtype.ECCEPW.DosGrid': '6 6 6', 'Runtype.ECCEPW.DosWidth': 0.15}),
    'si-lda-own-path': (SI, 'Energy', dict(BANDS, **{
        'Theory.ECCEPW.Functional': 'LDA', 'Theory.ECCEPW.CutoffLevel': 'Own value', 'Theory.PW.EcutWfc': 30,
        'Runtype.ECCEPW.BandPath': 'L 0.5 0.5 0.5; G 0 0 0; X 0.5 0 0.5', 'Runtype.PW.PrintStress': 1})),
    'si-relax': (SI_PUSHED, 'Geometry', {'Theory.ECCEPW.CutoffLevel': 'Low'}),
    'al-metal': (AL, 'Energy', dict(METAL, **{'Theory.PW.KPointsNk%d' % i: 8 for i in (1, 2, 3)})),
    'al-cell': (AL, 'Geometry', dict(METAL, **{'Runtype.PW.OptimizeCell': 1, 'Theory.PW.Smearing': 'Gaussian',
                                              'Theory.PW.KPointsSk1': 1, 'Theory.PW.KPointsSk2': 1,
                                              'Theory.PW.KPointsSk3': 1, 'Runtype.ECCEPW.Pressure': 1.5})),
    'h2-box': (H2, 'Energy', {'Theory.PW.KPointScheme': 'Gamma point only', 'Theory.ECCEPW.CutoffLevel': 'Low'}),
    'fe-metal': (([('Fe', [0, 0, 0])], bcc(2.83)), 'Energy', dict(METAL, **BANDS)),
    'fe-spin': (([('Fe', [0, 0, 0])], bcc(2.83)), 'Energy', dict(METAL, **{
        'Theory.ECCEPW.Spin': 1, 'Theory.ECCEPW.StartMoment': 2.2, 'Theory.ECCEPW.CutoffLevel': 'Low',
        'Theory.PW.KPointsNk1': 4, 'Theory.PW.KPointsNk2': 4, 'Theory.PW.KPointsNk3': 4})),
    'o2-triplet': (([('O', [0, 0, 0]), ('O', [0, 0, 1.2])], cube(6.0)), 'Energy', {
        'Multiplicity': 3, 'Theory.PW.KPointScheme': 'Gamma point only', 'Theory.ECCEPW.CutoffLevel': 'Low'}),
    'si-card': (SI, 'Energy', {'Theory.ECCEPW.Device': 'Graphics card (NVIDIA)'}),
    'si-automatic': (SI, 'Energy', {'Theory.ECCEPW.Device': 'Automatic'}),
    'si-d3': (SI, 'Energy', D3),
    'graphite-d3': (GRAPHITE, 'Geometry', dict(D3, **{'Runtype.PW.OptimizeCell': 1, 'Theory.PW.KPointsNk3': 2})),
    'graphene-bands': (GRAPHENE, 'Energy', dict(BANDS, **{'Theory.PW.KPointsNk3': 1})),
}
REFUSED = [
    ('an element without a file', ([('Si', [0, 0, 0]), ('U', [1, 1, 1])], fcc(5)), 'Energy', {},
     'no PBE pseudopotential for U comes with ECCE-PW; it has Ag, Al'),
    ('LDA for another element than Si', AL, 'Energy', dict(METAL, **{'Theory.ECCEPW.Functional': 'LDA'}), 'Use PBE'),
    ('dispersion with LDA', SI, 'Energy', dict(D3, **{'Theory.ECCEPW.Functional': 'LDA'}), 'parameters for PBE and none for LDA'),
    ('another dispersion correction', SI, 'Energy', {'Theory.PW.Dispersion': 'Grimme D2'}, "'Grimme D2' is not offered"),
    ('another device', SI, 'Energy', {'Theory.ECCEPW.Device': 'GPU'}, "'GPU' is not offered"),
    ('no lattice', (SI[0], None), 'Energy', {}, 'has no lattice'),
    ('a flat cell', (SI[0], [[1, 0, 0], [0, 1, 0], [1, 1, 0]]), 'Energy', {}, 'do not span a cell'),
    ('an odd number of electrons', AL, 'Energy', {}, '3 valence electrons, an odd number: choose Smearing'),
    # What the editor sends for one aluminium atom with a density of states: a doublet.
    ('a metal with the default occupations', AL, 'Energy', {'Multiplicity': 2, 'Runtype.ECCEPW.Dos': 1},
     '3 valence electrons, an odd number: choose Smearing'),
    ('an odd charge', SI, 'Energy', {'Charge': 1}, '7 valence electrons, an odd number'),
    ('a charge and the stress', SI, 'Energy', {'Charge': 2, 'Runtype.PW.PrintStress': 1}, 'no stress for a charged cell'),
    ('a charge and the cell', SI, 'Geometry', {'Charge': 2, 'Runtype.PW.OptimizeCell': 1}, 'cell of a charged structure'),
    ('a displacement of nothing', SI, 'Vibration', {'Runtype.ECCEPW.VibStep': 0}, 'displacement of the atoms must be'),
    ('a doublet of an even cell', SI, 'Energy', {'Multiplicity': 2}, 'needs 1 unpaired electrons'),
    ('spin of an insulator without a moment', SI, 'Energy', {'Theory.ECCEPW.Spin': 1}, 'needs a total moment'),
    ('a density of states with spin', SI, 'Energy', {'Theory.ECCEPW.Spin': 1, 'Theory.ECCEPW.FixMoment': 1,
                                                    'Runtype.ECCEPW.Dos': 1}, 'density of states with spin'),
    ('a run type it has not', SI, 'Dynamics', {}, "unsupported runtype 'Dynamics'"),
    ('a lattice without a path', MONOCLINIC, 'Energy', BANDS, 'no path is known for this lattice'),
    ('a broken path', SI, 'Energy', dict(BANDS, **{'Runtype.ECCEPW.BandPath': 'L 0.5 0.5; G 0 0 0'}), "has 'L 0.5 0.5'"),
    ('a grid of two numbers', SI, 'Energy', {'Runtype.ECCEPW.Dos': 1, 'Runtype.ECCEPW.DosGrid': '6 6'},
     'three whole numbers'),
    ('a negative width', SI, 'Energy', {'Runtype.ECCEPW.Dos': 1, 'Runtype.ECCEPW.DosWidth': -1}, 'cannot be negative'),
    ('a cutoff of zero', SI, 'Energy', {'Theory.ECCEPW.CutoffLevel': 'Own value', 'Theory.PW.EcutWfc': 0},
     'the cutoff must be a positive number'),
    ('no atoms', ([], fcc(5)), 'Energy', {}, 'no atoms'),
]


def deck(folder, structure, runtype, settings):
    folder.mkdir(parents=True)
    values = {'title': 'test', 'Category': 'PW', 'Theory': 'PW', 'RunType': runtype, 'Charge': 0}
    values.update({('ES.' + k if '.' in k else k): v for k, v in settings.items()})
    (folder / 'x.param').write_text(''.join('%s: %s\n' % kv for kv in values.items()))
    (folder / 'x.frag').write_text(frag(*structure))
    (folder / 'x.epwin').write_bytes((PARSERS / 'eccepw.tpl').read_bytes())
    proc = subprocess.run([sys.executable, str(PARSERS / 'ai.eccepw'), '-p', '-f', '-n', 'x', '-t', 'x.epwin'],
                          cwd=str(folder), stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    return (None if proc.returncode else (folder / 'x.epwin').read_bytes().decode()), proc.stderr


def tables():
    for name, table in ai.TABLES.items():
        there = {f.stem: int(float(re.search(r'z_valence="([^"]+)"', f.read_text())[1]))
                 for f in (PSEUDO / name.lower()).glob('*.upf')}
        check(there == {k: v[0] for k, v in table.items()}, name + ': elements and electrons are those of the files', there)
    for name, vectors, count in (('face-centred cubic', fcc(4), 6), ('body-centred cubic', bcc(3), 6),
                                 ('simple cubic', cube(4), 6)):
        found = pw_lattice.path(vectors)
        check(found and found[0] == name and len(found[1]) == count, name + ' is recognised', found)
    # X and L of fcc are known in the vectors of this primitive cell, up to symmetry.
    corners = dict(pw_lattice.path(fcc(4))[1])
    check(sorted(round(abs(x), 6) for x in corners['X']) == [0, .5, .5] and
          [round(x, 6) for x in corners['L']] == [.5, .5, .5], 'X and L of fcc', corners)


def registered():
    spec = build_pack.read_spec(REPO / 'packs/ECCE-PW/pack.txt')
    files = [path for _, path in build_pack.tree_files(spec)]
    check(len(files) == 13 and all(f.is_file() for f in files), 'the files of the pack', files)
    check(spec.get('offer') == 'ECCE_OFFER_PW' and 'ECCE-PW' in build_pack.preinstalled(), 'comes with ECCE, unless its switch is off')
    edml = (REPO / 'data/client/cap/ECCE-PW.edml').read_text()
    source = (PARSERS / 'ai.eccepw').read_text()
    read = {re.sub(r'%d$', '', k) for k in re.findall(r"'(ES\.[\w.%]+)'", source)}
    offered = set()
    for part in ('theory', 'runtype'):
        dialog = (REPO / ('scripts/codereg/eccepw%s.dlg' % part)).read_text()
        offered |= set(re.findall(r'name=(ES\.\S+)', dialog))
        check('eccepw%s.dlg' % part in edml and not (REPO / ('scripts/codereg/eccepw%s.py' % part)).exists(),
              part + ': the native dialog only')
    offered = {re.sub(r'(KPoints[NS]k)[123]$', r'\1', k) for k in offered}
    check(offered == read, 'the generator reads every setting and no other', sorted(offered ^ read))
    check(set(re.findall(r'key="(ES[^"]+)"', edml)) <= offered, 'the summary shows settings that exist')


def verify(folder, text):
    folder.mkdir(exist_ok=True)
    path = folder / 'check.epwin'
    path.write_text(text)
    proc = subprocess.run([sys.executable, str(PARSERS / 'verifyinput'), '-f', str(path), '-c', 'ECCE-PW', '-a', '2'],
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return proc.stdout


def checker(top):
    cpp = (REPO / 'src/pw/input.cpp').read_text()
    real = set(re.findall(r'key == "([a-z_]+)"', cpp[cpp.index('key == "title"'):cpp.index('unknown keyword')]))
    check(len(real) > 20 and real == eccepw_check.KEYWORDS, 'the checker knows the keywords of input.cpp',
          sorted(real ^ eccepw_check.KEYWORDS))
    for golden in sorted((HERE / 'ecce_golden').glob('*.epwin')):
        out = verify(top, golden.read_text())
        check('BAD' not in out and 'UNSURE' not in out and 'GOOD|0|input' in out, 'no note on ' + golden.name, out)
    si = (HERE / 'ecce_golden/si-energy.epwin').read_text()
    al_spin = (HERE / 'ecce_golden/al-metal.epwin').read_text() + 'spin yes\ntotal_moment 0\n'
    cases = (
        ('an unknown keyword', si.replace('cutoff', 'cutof', 1), 'has no keyword "cutof"'),
        ('a pressure without cell relaxation', si + 'pressure 10 gpa\n', 'the cell is not relaxed'),
        ('a charge with the stress', si.replace('stress no', 'stress yes') + 'charge 2\n', 'gives no stress and does not relax'),
        ('an odd charge', si + 'charge 1\n', '7 valence electrons'),
        ('a step without vibrations', si + 'vibration_step 0.01 angstrom\n', 'without "vibrations yes"'),
        ('dispersion with LDA', si.replace('functional pbe', 'functional lda\ndispersion d3bj'), 'none for LDA'),
        ('no k-points', re.sub(r'^kpoints .*\n', '', si, flags=re.M), 'There are no k-points'),
        ('k-points twice', si + 'kpoints 2 2 2\n', 'given twice'),
        ('a wrong shift', re.sub(r'^kpoints .*', 'kpoints 4 4 4 shift 0.3 0 0', si, flags=re.M), 'is 0 or 0.5'),
        ('an element without pseudopotential', si.replace('  Si ', '  Xe ', 1), 'no pseudopotential for Xe'),
        ('an odd electron count', si.replace('  Si 1.', '  Al 1.', 1), '7 valence electrons'),
        ('a cutoff of zero', re.sub(r'^cutoff .*', 'cutoff 0 ry', si, flags=re.M), 'cutoff is missing or not above zero'),
        ('a start moment of an element not there', si + 'spin yes\nstart_moment Fe 3\ntotal_moment 0\n', 'no atom called Fe'),
        ('spin with an odd electron count', al_spin, 'cannot be made with 3 valence electrons'),
        ('a density of states with spin', si + 'spin yes\ntotal_moment 0\ndos yes\n', 'density of states'),
    )
    for what, text, expected in cases:
        out = verify(top, text)
        check('BAD|' in out and expected in out, 'the checker finds ' + what, out)
    low = re.sub(r'^cutoff .*', 'cutoff 20 ry', si, flags=re.M)
    said = 'UNSURE|{}|cutoff|The cutoff of 20 Ry is below the lowest recommended'.format(low.split('\n').index('cutoff 20 ry') + 1)
    out = verify(top, low)
    check(said in out and 'silicon' not in out and ' Si, 28 Ry' in out and 'relaxed cell' not in out, 'a low cutoff is found', out)
    for cutoff in ('10 ha', '272 ev', '20 rydberg'):
        check('is below the lowest recommended' in verify(top, low.replace('20 ry', cutoff)), 'a low cutoff in ' + cutoff.split()[1])
    out = verify(top, low.replace('relax no', '') + 'relax cell\n')
    check('relaxed cell can come out' in out and 'BAD' not in out, 'a low cutoff with a cell relaxation says more, and never blocks', out)
    check('below the lowest' not in verify(top, low.replace('Si Si.upf', 'Si own.upf')), "another pseudopotential file has a cutoff of its own")
    metal = (HERE / 'ecce_golden/al-metal.epwin').read_text()
    two = re.sub(r'^  Al .*\n', r'\g<0>  Al 1.0 1.0 1.0\n', metal, count=1, flags=re.M)
    alone = re.sub(r'^kpoints .*', 'kpoints 1 1 1', two, flags=re.M)
    check('only the Gamma point' in verify(top, alone) and 'only the Gamma point' not in verify(top, two) and
          'only the Gamma point' not in verify(top, alone.replace('kpoints 1 1 1', 'kpoints 1 1 1 shift 0.5 0.5 0.5')),
          'metal atoms with the Gamma point alone are found')
    check('electrons' in verify(top, re.sub(r'^smearing .*\n', '', metal, flags=re.M)),
          'an odd count without smearing is found')


def metals(top):
    """An even number of electrons is written with fixed occupations, but not without a word."""
    atoms = [[0, 0, 0], [0, 2.02, 2.02], [2.02, 0, 2.02], [2.02, 2.02, 0]]
    gold = ([('Cs', [0, 0, 0]), ('Au', [2.13] * 3)], cube(4.26))
    for what, structure, settings, warned in (
            ('four Al', ([('Al', p) for p in atoms], cube(4.04)), {}, True),
            ('four Al with smearing', ([('Al', p) for p in atoms], cube(4.04)), METAL, False),
            ('CsAu, a semiconductor', gold, {}, False), ('silicon', SI, {}, False)):
        text, said = deck(top / ('metal ' + what), structure, 'Energy', settings)
        check(text is not None and ('warning [kpoints]: all atoms' in said) == warned,
              what + (': a warning' if warned else ': no warning'), said)


def job(top, program):
    """The job script of gensub: the files copied, the threads, the exit state."""
    home = top / 'ecce'
    for folder in ('scripts', 'siteconfig', 'bin', 'data/client'):
        (home / folder).mkdir(parents=True)
    for name in ('gensub', 'ecce_cshtosh.py'):
        shutil.copy2(str(REPO / 'scripts' / name), str(home / 'scripts'))
    shutil.copytree(str(PARSERS), str(home / 'scripts/parsers'))
    shutil.copytree(str(PSEUDO), str(home / 'data/client/pseudodojo'))
    (home / 'siteconfig/submit.site').write_text('')
    (home / 'siteconfig/Machines').write_text('localhost\tlocalhost\tGeneric\tLocal\tUnspecified\t64:1\tssh\t:ORCA\tWS\n')
    stand_in = '#!/bin/sh\necho "threads $OMP_NUM_THREADS"\nls Si.upf && echo "ecce-pw finished normally"\n'
    (home / 'bin/ecce-pw').write_text(stand_in if not program else '#!/bin/sh\nexec "%s" "$@"\n' % program)
    (home / 'bin/ecce-pw').chmod(0o755)
    env = {k: v for k, v in os.environ.items() if k not in ('ECCE_ECCEPW', 'ECCE_PSEUDODOJO', 'OMP_NUM_THREADS')}
    env.update(ECCE_HOME=str(home), ECCE_REALUSERHOME=str(top), HOME=str(top))
    for name, extra, state in (('good', '', '0'), ('nofile', 'pseudo Xx Xx.upf\n', None)):
        run = top / name
        run.mkdir(parents=True)
        (run / 'eccepw.epwin').write_text((HERE / 'ecce_golden/si-energy.epwin').read_text().replace(
            'kpoints 4 4 4', 'kpoints 1 1 1') + extra)
        made = subprocess.run([sys.executable, str(home / 'scripts/gensub'), '-H', 'localhost', '-Q', 'Shell',
                               '-c', 'ECCE-PW', '-r', str(run), '-i', 'eccepw.epwin', '-o', 'eccepw.epwout',
                               '-f', 'submit__pw', '-n', '2'],
                              cwd=str(run), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        if not check((run / 'submit__pw').exists(), name + ': gensub writes the job script', made.stdout):
            continue
        done = subprocess.run(['sh', 'submit__pw'], cwd=str(run), env=env, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, universal_newlines=True)
        out = (run / 'eccepw.epwout').read_text() if (run / 'eccepw.epwout').exists() else ''
        everything = out + done.stdout + ''.join(p.read_text() for p in run.glob('*log*') if p.is_file())
        found = re.search(r'Final exit status = (\S+)', everything)
        if state is None:
            check('finished normally' not in out and not (found and found.group(1) == '0'),
                  'a missing pseudopotential file fails the job', everything)
        else:
            check('ecce-pw finished normally' in out and found and found.group(1) == state,
                  'the bundled program ran beside its pseudopotentials', everything)


def calculate(program, folder, text, whole):
    folder.mkdir()
    functional = re.search(r'^functional (\w+)', text, re.M)[1]
    for name in re.findall(r'^pseudo \S+ (\S+)', text, re.M):
        shutil.copy(str(PSEUDO / functional / name), str(folder))
    if not whole:
        # Gamma only: the largest cell then takes a second, and all words are read.
        text = re.sub(r'^kpoints .*', 'kpoints 1 1 1', text, flags=re.M) + '\nmax_iterations 1\n'
        text = re.sub(r'^cutoff .*', 'cutoff 12 ry', re.sub(r'^relax .*', 'relax no', re.sub(r'^pressure .*\n', '', text, flags=re.M), flags=re.M), flags=re.M)
    (folder / 'x.epwin').write_text(text)
    start = time.time()
    proc = subprocess.run([program, '--threads', '2', 'x.epwin'], cwd=str(folder), env=dict(os.environ, OMP_NUM_THREADS='2'),
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return proc.returncode, proc.stdout, time.time() - start


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--update', action='store_true')
    parser.add_argument('--program')
    parser.add_argument('--run', nargs='*')
    args = parser.parse_args()
    tables()
    registered()
    top = Path(tempfile.mkdtemp(prefix='eccepw_'))
    try:
        checker(top / 'verify')
        for name, (structure, runtype, settings) in CASES.items():
            text, said = deck(top / name, structure, runtype, settings)
            golden = HERE / 'ecce_golden' / (name + '.epwin')
            if args.update and text:
                golden.parent.mkdir(exist_ok=True)
                golden.write_bytes(text.encode())
            check(text is not None and golden.is_file() and text == golden.read_bytes().decode(), name, said or text)
            if text and args.program and (not args.run or name in args.run):
                whole = args.run is not None
                code, out, took = calculate(os.path.abspath(args.program), top / name / 'run', text, whole)
                check(code == 0 if whole else code in (0, 241), '%s: ecce-pw, %.1f s' % (name, took), out[-600:])
        for number, (what, structure, runtype, settings, expected) in enumerate(REFUSED):
            text, said = deck(top / ('refused%d' % number), structure, runtype, settings)
            check(text is None and expected in said, 'refused: ' + what, said or text)
        metals(top)
        if os.name != 'nt':
            job(top / 'job', args.program and os.path.abspath(args.program))
    finally:
        shutil.rmtree(str(top))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
