#!/usr/bin/env python3
"""Replay original-Perl QE decks, side files, streams and exit status."""
import argparse
import base64
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
CORPUS = Path(__file__).with_name('fixtures') / 'ai-qe.json'
GOLDEN = Path(__file__).with_name('expected') / 'ai-qe.json'


def encoded(data):
    return base64.b64encode(data).decode('ascii')


def replay(case, script, directory, original=None):
    directory.mkdir(parents=True)
    for name, data in case['files'].items():
        path = directory / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(base64.b64decode(data))
    env = dict(os.environ, ECCE_HOME=str(original or REPO))
    env.pop('ECCE_AI_DEBUG', None)
    if case.get('debug'):
        env['ECCE_AI_DEBUG'] = '1'
    if case.get('functions'):
        names = [os.fsdecode(base64.b64decode(n)) for n in case['functions']]
        if original:
            command = ['perl', '-I' + str(script.parent), '-MQEFunctional', '-e',
                       'my $n = shift @ARGV; for (1..$n) { print QEFunctional::canonical(shift @ARGV), "\\n"; } '
                       'for (@ARGV) { print QEFunctional::ofFile($_), "\\n"; }', str(len(names))]
        else:
            command = [sys.executable, '-c',
                       'import os,sys; sys.path.insert(0,sys.argv.pop(1)); '
                       'from qe_functional import canonical,of_file; n=int(sys.argv[1]); '
                       'sys.stdout.buffer.write(b"".join(canonical(os.fsencode(s))+b"\\n" for s in sys.argv[2:2+n])+'
                       'b"".join(of_file(p)+b"\\n" for p in sys.argv[2+n:]))', str(script.parent), str(len(names))]
        command += names + case['headers']
    elif case.get('helper_defaults'):
        if original:
            command = ['perl', '-e',
                       'local $/; open(my $f,"<",shift @ARGV) or die $!; my $s=<$f>; '
                       '$s=substr($s,index($s,"\\nsub aiDebug {")); eval $s; die $@ if $@; '
                       'loadMasses(); print join("\\n",pseudoDir(),normalizeSymbol("  sI1  "),'
                       'atomicMass("Xx"),pseudoType("unknown.UPF"),pseudoTypePreference(),'
                       'Prefix(),FortranLogical("unset",1),numOr("unset","D"),intOr("unset",3)),"\\n";', str(script)]
        else:
            command = [sys.executable, '-c',
                       'import runpy,sys; sys.path.insert(0,sys.argv[1]); '
                       'q=runpy.run_path(sys.argv[2])["Qe"](); '
                       'sys.stdout.buffer.write(b"\\n".join([q.pseudoDir(),q.normalizeSymbol(b"  sI1  "),'
                       'b"%.15g" % q.atomicMass(b"Xx"),q.pseudoType(b"unknown.UPF"),q.pseudoTypePreference(),'
                       'q.Prefix(),q.FortranLogical("unset",1),q.numOr("unset",b"D"),'
                       'str(q.intOr("unset",3)).encode()])+b"\\n")', str(script.parent), str(script)]
    else:
        command = (['perl'] if original else []) + [str(script)] + case.get('args', ['-p', '-f', '-n', 'x', '-t', 'deck.tpl'])
    result = subprocess.run(command, cwd=str(directory), env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    # The recommendations are newer than the Perl original; pw_grid_test.py checks them.
    result.stderr = b''.join(x for x in result.stderr.splitlines(True) if not x.startswith(b'ai.qe hint ['))
    observed = {'stdout': result.stdout, 'stderr': result.stderr, 'rc': str(result.returncode).encode() + b'\n'}
    observed.update({'file-' + str(p.relative_to(directory)): p.read_bytes() for p in directory.rglob('*') if p.is_file()})
    for name, data in observed.items():
        path = directory / 'observed' / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    return {name: encoded(data) for name, data in observed.items()}


FCC = ('fragment\nlattice_vectors:\n0 2.715 2.715\n2.715 0 2.715\n2.715 2.715 0\nnum_atoms: 2\n'
       'atom_info: symbol cart\natom_list:\nSi 0 0 0\nSi 1.3575 1.3575 1.3575\n')
BASE = 'RunType: Energy\ntitle: si\nES.Theory.PW.PseudoDir: .\n'


def bands_checks(script, cases):
    """Band-structure input (#153) has no original-Perl golden: check it directly."""
    files = next(c for c in cases if c['name'] == 'default')['files']
    problems = []

    def run(param, frag=FCC):
        with tempfile.TemporaryDirectory(prefix='ai-qe-bands-') as tmp:
            directory = Path(tmp)
            for n, data in files.items():
                (directory / n).write_bytes(base64.b64decode(data))
            (directory / 'Si.pbe-rrkjus.UPF').write_text('<PP_HEADER z_valence="4.0"/>\n')
            with open(str(directory / 'deck.tpl'), 'a') as tpl:
                tpl.write('##QEBands##\n##QEDos##\n')
            (directory / 'x.param').write_text(BASE + param)
            (directory / 'x.frag').write_text(frag)
            r = subprocess.run([sys.executable, str(script), '-p', '-f', '-n', 'x', '-t', 'deck.tpl'], cwd=str(directory),
                               env=dict(os.environ, ECCE_HOME=str(REPO)), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            return r.returncode, (directory / 'deck.tpl').read_text(errors='replace'), r.stderr.decode(errors='replace')

    def expect(name, ok, why):
        if not ok:
            problems.append(name + ': ' + why)

    rc, deck, err = run('ES.Runtype.PW.Bands: 0\n')
    expect('off', rc == 0 and 'ecce-bands' not in deck and "'bands'" not in deck, 'a band run without the box')
    # What the Calculation Editor shows of the pseudopotentials (#395).
    atoms = deck.split('ATOMIC_POSITIONS')[1].count('\n  Si')
    expect('valence', atoms > 0 and 'ai.qe fact: Valence electrons in this run: %d (Si 4 per atom, from the pseudopotentials)\n' % (4 * atoms) in err,
           '%d atoms: %s' % (atoms, err[:200]))
    rc, deck, err = run('ES.Runtype.PW.Bands: 0\nCharge: 1\n')
    expect('valence of an ion', 'this run: %d (Si 4 per atom, from the pseudopotentials; charge +1)' % (4 * atoms - 1) in err, err[:200])
    rc, deck, err = run('ES.Runtype.PW.Bands: 1\nES.Runtype.PW.BandSteps: 10\n')
    expect('default path', rc == 0, 'rc %d %s' % (rc, err[:200]))
    expect('default path', deck.count("calculation = 'bands'") == 1 and 'K_POINTS crystal_b' in deck, 'no bands input')
    expect('default path', len([l for l in deck.splitlines() if l.startswith('! ecce-bands')]) == 1, 'marker line')
    expect('default path', 'nbnd =' in deck, 'no nbnd')
    rc, deck, err = run('ES.Runtype.PW.Bands: 1\nES.Runtype.PW.BandSteps: 5\n'
                        'ES.Runtype.PW.BandPath: L 0.5 0.5 0.5; G 0 0 0; X 0.5 0 0.5\n')
    first = [l for l in deck.splitlines() if l.startswith('! ecce-bands')]
    expect('own path', rc == 0 and first == ['! ecce-bands L 1 G 6 X 11'], 'marker ' + str(first))
    rc, deck, err = run('ES.Runtype.PW.Bands: 1\nES.Runtype.PW.BandPath: L 0.5 0.5; G 0 0 0\n')
    expect('broken path', rc == 255 and 'L 0.5 0.5' in err, 'rc %d %s' % (rc, err[:200]))
    rc, deck, err = run('ES.Runtype.PW.Bands: 1\nES.Runtype.PW.BandSteps: 0\n')
    expect('zero steps', rc == 255 and 'points per line' in err, 'rc %d %s' % (rc, err[:200]))
    dos = 'ES.Runtype.PW.Dos: 1\n'
    rc, deck, err = run(dos)
    if rc or '! ecce-dos ' not in deck or "calculation = 'nscf'" not in deck or '  nbnd = ' not in deck or not deck.rstrip().endswith(' 0 0 0'):
        problems.append('dos: rc %d %s' % (rc, err))
    rc, deck, err = run(dos + 'ES.Runtype.PW.DosGrid: 6, 6 4\nES.Runtype.PW.DosWidth: 0.15\nES.Runtype.PW.Bands: 1\n')
    if rc or '! ecce-dos 6 6 4 0.15\n' not in deck or not deck.rstrip().endswith('K_POINTS automatic\n  6 6 4 0 0 0') or \
            not 0 < deck.find('! ecce-bands') < deck.find('! ecce-dos'):
        problems.append('dos with a grid: rc %d %s' % (rc, err))
    rc, deck, err = run(dos + 'ES.Runtype.PW.DosGrid: 6 6 4\nES.Runtype.PW.DosByElement: 1\n')
    expect('dos by element', rc == 0 and '! ecce-pdos 6 6 4 0\n' in deck and '! ecce-dos' not in deck, 'rc %d %s' % (rc, err[:200]))
    expect('dos by element names every atom', '! ecce-sites ' in deck and deck.index('! ecce-sites ') > deck.index('! ecce-pdos '), deck[-900:])
    rc, deck, err = run('ES.Runtype.PW.DosByElement: 1\n')
    expect('by element without a dos', rc == 0 and 'ecce-pdos' not in deck, 'rc %d %s' % (rc, err[:200]))
    for bad in ('ES.Runtype.PW.DosGrid: 6 6\n', 'ES.Runtype.PW.DosGrid: 6 0 6\n', 'ES.Runtype.PW.DosWidth: -1\n'):
        rc, deck, err = run(dos + bad)
        if not rc or not err:
            problems.append('dos accepts ' + bad)
    # Spin: both runs are written, with the moment on the marker line for the count of filled bands.
    rc, deck, err = run('ES.Runtype.PW.Bands: 1\nES.Runtype.PW.Dos: 1\nES.Theory.PW.SpinType: Unrestricted\n')
    marks = [l for l in deck.splitlines() if l.startswith('! ecce-')]
    expect('spin', rc == 0 and len(marks) == 2 and all(l.endswith(' moment 0') for l in marks), 'rc %d %s %s' % (rc, err[:200], marks))
    expect('spin', deck.count('nspin = 2') == 3, 'nspin in every input')
    rc, deck, err = run('ES.Runtype.PW.Bands: 1\nES.Runtype.PW.Dos: 1\nChemSys.Multiplicity: 3\n')
    marks = [l for l in deck.splitlines() if l.startswith('! ecce-')]
    expect('triplet', rc == 0 and all(l.endswith(' moment 2') for l in marks), 'marks %s' % marks)
    rc, deck, err = run('ES.Runtype.PW.Bands: 1\n')
    expect('no spin', ' moment' not in deck, 'moment without spin')
    rc, deck, err = run('ES.Runtype.PW.Bands: 1\n', 'fragment\nnum_atoms: 1\natom_info: symbol cart\natom_list:\nH 0 0 0\n')
    expect('no cell', rc != 0 and 'ecce-bands' not in deck, 'molecule accepted, rc %d' % rc)
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--original', type=Path, help='original tree, capture Perl goldens')
    ap.add_argument('--golden', type=Path, default=GOLDEN)
    ap.add_argument('--artifacts', type=Path)
    args = ap.parse_args()
    cases = json.loads(CORPUS.read_text())
    assert cases and len({c['name'] for c in cases}) == len(cases), 'empty or duplicate corpus'
    expected = {} if args.original else json.loads(args.golden.read_text())
    script = (args.original / 'scripts/parsers' if args.original else
              Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')) / 'ai.qe'
    if args.original:
        assert script.read_bytes().startswith(b'#!/usr/bin/env perl'), 'capture requires original Perl'
    results, differences = {}, []
    with tempfile.TemporaryDirectory(prefix='ai-qe-') as tmp:
        root = args.artifacts or Path(tmp)
        for case in cases:
            name = case['name']
            results[name] = replay(case, script, root / name, args.original)
            if not args.original:
                for field in sorted(set(results[name]) | set(expected.get(name, {}))):
                    if results[name].get(field) != expected.get(name, {}).get(field):
                        differences.append(name + ': ' + field)
        if args.original:
            args.golden.write_text(json.dumps(results, sort_keys=True, indent=2) + '\n')
        else:
            assert set(results) == set(expected), 'case set differs'
            problems = bands_checks(script, cases)
            assert not problems, '\n' + '\n'.join(problems)
            assert not differences, '\n' + '\n'.join(differences)
    print(('CAPTURED' if args.original else 'PASS') + ': %d original-Perl QE cases; every file, stdout, stderr and rc' % len(cases))


if __name__ == '__main__':
    main()
