#!/usr/bin/env python3
"""Replay db/energy/vib against original-Perl byte goldens.

--capture TREE writes the golden using TREE/scripts/parsers, with perl.
--artifacts DIR saves each input, stdout, stderr, rc and all written files.
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from eccejobmonitor_sim import read_desc, replay
import cases

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SCRIPTS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')
GOLDEN = HERE / 'expected/g16-c-bytes.json'
NAMES = ('gaussian-16.db', 'gaussian-16.energy', 'gaussian-16.vib')
TOKENS = (b'\xc2\xa0', b'\xd9\xa3', b'\xc3\x85', b'*****', b'3x', b'', b'\xff')


def inputs():
    desc = read_desc(str(SCRIPTS / 'gaussian-16.desc'))
    sources = [(c['name'], HERE / 'fixtures' / c['fixture'], c['parse_args'])
               for c in cases.CASES if c['desc'] == 'gaussian-16.desc'
               # A fixture made after the Perl was retired has no Perl answer.
               and c['name'] not in ('g16-nh3-opt-scf-failed', 'g16-methyloxirane-optrot')]
    sources.extend((name, REPO / source, ('.', runtype, 'SCF', 'RHF', '0'))
                   for name, source, runtype in (
                       ('jobstore-n2', 'tests/jobstore/fixtures/N2-1/g16.g16out', 'Energy'),
                       ('workflow-reactant', 'data/client/examples/workflows/sn2-cl-ch3br/g16-reactant/sn2_reactant.out', 'Geometry'),
                       ('workflow-irc', 'data/client/examples/workflows/sn2-cl-ch3br/g16-irc/sn2_irc.out', 'IRC')))
    counts = dict.fromkeys(NAMES, 0)
    clean = {}
    with tempfile.TemporaryDirectory(prefix='ecce-g16-c-replay-') as tmp:
        for name, source, args in sources:
            # The simulator reads text. Latin1 is a reversible envelope so its
            # block selection does not replace stray bytes before the parser.
            path = Path(tmp) / 'feed.log'
            path.write_text(source.read_bytes().decode('latin1'), encoding='utf-8')
            result = replay(desc, str(path))
            # <S**2> and the harmonic order ([ANHARMORDER]) came after the port:
            # their blocks have no number in the Perl's answers.
            blocks = [b for b in result.blocks
                      if b.entry.script not in ('gaussian-16.s2', 'gaussian-16.anharmorder')]
            for i, block in enumerate(blocks):
                script = block.entry.script
                if not block.delivered or script not in NAMES:
                    continue
                data = block.text.encode('latin1')
                counts[script] += 1
                clean.setdefault(script, data)
                yield '{}-{}-{}'.format(name, i, script), script, args, data, {}
    assert all(counts.values()), counts
    # Clean real feeds plus ignored NBSP-led decoys and an invalid byte.
    # These must retain the clean feed's output verbatim.
    for script, data in sorted(clean.items()):
        yield 'clean-' + script, script, ('.', 'GeoVib', 'SCF', 'RHF', '0'), data, {}
        yield 'decoy-' + script, script, ('.', 'GeoVib', 'SCF', 'RHF', '0'), data + b'\xc2\xa0\xd9\xa3 \xc3\x85 ***** 3x \xff\n', {}
    # Every archive regex / numeric site, and all theory-selection branches.
    archive = b'\\HF={v}\\MP2={v}\\MP3={v}\\MP4DQ={v}\\MP4SDQ={v}\\MP4SDTQ={v}\\MP5={v}\\CCD={v}\\CCSD={v}\\CCSD(T)={v}\\CIS={v}\\CISD={v}\\MP4D={v}\\QCISD={v}\\QCISD(T)={v}\\S2={v}\\S2A={v}\\Polar={v},2,3,4,5,6\\HyperPolar={v},2,3\\\n'
    for j, token in enumerate(TOKENS):
        for site in ('archive', 'leading', 'cpu-days', 'cpu-hours', 'cpu-minutes', 'cpu-seconds'):
            cpu = [b'1', b'2', b'3', b'4.5']
            if site.startswith('cpu-'):
                cpu[('days', 'hours', 'minutes', 'seconds').index(site[4:])] = token
            body = archive.replace(b'{v}', token if site == 'archive' else b'1.25')
            if site == 'leading':
                body = token + body
            body += b' Job cpu time: ' + b'%s days %s hours %s minutes %s seconds\n' % tuple(cpu)
            yield 'db-{}-{}'.format(site, j), NAMES[0], ('.', 'Energy', 'SCF', 'RHF'), body, {}
    for theory in ('QCISD', 'QCISD(T)', 'qcisd(t)', 'MP2', 'MP3', 'MP4(DQ)', 'MP4(SDQ)', 'MP4', 'MP4(FC)', 'MP5', 'CCD', 'CCSD', 'CCSD(T)', 'CIS', 'CISD', 'DFT', 'CNDO', 'INDO', 'MINDO3', 'MNDO', 'AM1', 'PM3'):
        yield 'db-theory-' + theory, NAMES[0], ('.', 'Energy', 'SE' if theory in ('CNDO', 'INDO', 'MINDO3', 'MNDO', 'AM1', 'PM3') else 'SCF', theory), archive.replace(b'{v}', b'-1.234D+02'), {}
    # The energy parser passes numbers through, changing only the first D.
    branches = [(b' EUMP2 = {v}', 'MP2'), (b' EUMP3 = {v}', 'MP3'),
                (b' UMP4(DQ) = {v}', 'MP4(DQ)'), (b' UMP4(SDQ) = {v}', 'MP4(SDQ)'),
                (b' UMP4(SDTQ) = {v}', 'MP4'), (b' MP5 = {v}', 'MP5'),
                (b' ECCSD(T) = {v}', 'CCSD(T)'), (b' E(CI) = {v}', 'CISD'),
                (b' E(Cis) = {v}', 'CIS'), (b' E(CORR) = {v}', 'CCD'),
                (b' E(CORR) = {v}', 'QCISD'), (b' E(CORR) = {v}', 'CCSD'),
                (b' SCF Done: E(RHF) = {v} A.U.', 'RHF')]
    branches += [(name.encode('ascii') + b'\n Energy = {v} NIter 2', theory)
                 for name, theory in (('CNDO', 'CNDO'), ('INDO', 'INDO'), ('MINDO/3', 'MINDO3'), ('MNDO', 'MNDO'), ('AM1', 'AM1'), ('PM3', 'PM3'))]
    for i, (template, theory) in enumerate(branches):
        for j, token in enumerate(TOKENS + (b'-1.234D+02',)):
            for runtype in ('Geometry', 'IRC'):
                yield 'energy-{}-{}-{}'.format(i, j, runtype), NAMES[1], ('.', runtype, 'SCF', theory), template.replace(b'{v}', token) + b'\n', {}
        if theory in ('CISD', 'CCD', 'QCISD'):
            yield 'energy-last-' + theory, NAMES[1], ('.', 'Geometry', 'SCF', theory), template.replace(b'{v}', b'1D+00') + b'\n' + template.replace(b'{v}', b'2D+00') + b'\n', {}
            for j, token in enumerate(TOKENS):
                yield 'energy-last-{}-{}'.format(theory, j), NAMES[1], ('.', 'Geometry', 'SCF', theory), template.replace(b'{v}', b'1D+00') + b'\n' + template.replace(b'{v}', token) + b'\n', {}
    for flag in ('g16TdOpt',):
        yield 'energy-td-flag', NAMES[1], ('.', 'Transition State', 'SCF', 'RHF'), b' SCF Done: E(RHF) = -1.25 A.U.\n', {flag: b''}
    # Vibration: mode-number \d, header \s, symmetry/attribute splits,
    # atom-index numeric coercion, and 1/2/3-mode coordinate regexes.
    for count in (1, 2, 3):
        for j, token in enumerate(TOKENS + (b'1.25',)):
            for site in ('mode', 'symmetry', 'frequency', 'ir', 'raman', 'atom', 'index', 'coordinate', 'header', 'hp-header'):
                def value(name, default):
                    return token if site == name else default
                nums = b' 1 2 3\n' if count != 1 else b' 1\n'
                if site == 'mode':
                    nums = b' ' + token + (b' 2 3\n' if count != 1 else b'\n')
                body = value('hp-header', b' normal coordinates:') + b'\n' + nums
                body += b' ' + b' '.join([value('symmetry', b'A?')] * count) + b'\n'
                body += b' Frequencies -- ' + b' '.join([value('frequency', b'100.0')] * count) + b'\n'
                body += b' Red. masses -- 1\n Frc consts -- 2\n'
                body += b' IR Inten -- ' + b' '.join([value('ir', b'3.0')] * count) + b'\n'
                body += b' Raman Activ -- ' + b' '.join([value('raman', b'4.0')] * count) + b'\n'
                body += value('header', b' Atom AN X Y Z') + b'\n'
                for atom in (b'1', b'2'):
                    body += b' ' + value('index', atom) + b' ' + value('atom', b'1') + b' ' + b' '.join([value('coordinate', b'0.125')] * (3 * count)) + b'\n'
                body += b'\n'
                yield 'vib-{}-{}-{}'.format(count, site, j), NAMES[2], ('.', 'Vibration', 'SCF', 'RHF'), body, {}
    yield 'empty-db', NAMES[0], (), b'', {}
    yield 'empty-db-pair', NAMES[0], (), b'\\=\\HF=\\=2\\S2=0\\\n', {}
    yield 'empty-energy', NAMES[1], ('.', 'Geometry', 'SCF', 'RHF'), b'', {}
    yield 'empty-vib', NAMES[2], (), b'', {}

    ordinary = (b' 1 2 3\n A A A\n Frequencies -- 10 20 30\n'
                b' IR Inten -- 1 2 3\n Raman Activ -- 4 5 6\n'
                b' Atom AN X Y Z\n 1 1 .1 .2 .3 .4 .5 .6 .7 .8 .9\n\n')
    for j, token in enumerate(TOKENS):
        for site, old, new in (
                ('header-space', b'Atom AN', b'Atom' + token + b'AN'),
                ('mode-second', b'1 2 3', b'1 ' + token + b' 3'),
                ('mode-third', b'1 2 3', b'1 2 ' + token),
                ('row-leading', b'\n 1 1 .1', b'\n' + token + b' 1 1 .1'),
                ('frequency-space', b'Frequencies -- ', b'Frequencies --' + token),
                ('coordinate-separator', b'.1 .2', b'.1' + token + b'.2')):
            yield 'vib-layout-{}-{}'.format(site, j), NAMES[2], (), ordinary.replace(old, new), {}
        hp = b'Coord' + token + b'Atom' + token + b'Element\n'
        yield 'vib-hp-space-' + str(j), NAMES[2], (), hp + ordinary, {}
        yield 'vib-harmonic-leading-' + str(j), NAMES[2], (), (b'Coord Atom Element\n'
              + token + b'Harmonic frequencies (cm**-1)\n' + ordinary), {}
        for count in (1, 2, 3):
            following = ordinary.replace(b'1 2 3', b'4 5 6' if count == 3 else (b'4 5' if count == 2 else b'4'))
            following = following.replace(b'4 5 6\n', b'4 5 ' + token + b'\n', 1) if count == 3 else following.replace(b'4', token, 1)
            yield 'vib-following-{}-{}'.format(count, j), NAMES[2], (), ordinary + following, {}
        for site, old, new in (
                ('cpu-space', b'1 days', b'1' + token + b'days'),
                ('cpu-colon', b'time:', b'time' + token + b':'),
                ('archive-space', b' HF=', token + b'HF='),
                ('archive-key', b'HF=', b'HF' + token + b'=')):
            data = b' HF=-1\\S2=0\\\n Job cpu time: 1 days 2 hours 3 minutes 4 seconds\n'
            yield 'db-layout-{}-{}'.format(site, j), NAMES[0], ('.', 'Energy', 'SCF', 'RHF'), data.replace(old, new), {}
    for count in (1, 2):
        following = (b' 4 5\n A A\n Frequencies -- 40 50\n Atom AN\n 1 1 .1 .2 .3 .4 .5 .6\n\n'
                     if count == 2 else b' 4\n A\n Frequencies -- 40\n Atom AN\n 1 1 .1 .2 .3\n\n')
        yield 'vib-final-' + str(count), NAMES[2], (), ordinary + following, {}
    for script, data in ((NAMES[1], b' SCF Done: E(RHF) = 3x'), (NAMES[2], ordinary[:-1])):
        yield 'no-final-lf-' + script, script, ('.', 'Geometry', 'SCF', 'RHF'), data, {}


def run(tree, interpreter, script, args, data, initial):
    with tempfile.TemporaryDirectory(prefix='ecce-g16-c-bytes-') as tmp:
        work = Path(tmp)
        for name, body in initial.items():
            (work / name).write_bytes(body)
        folder = SCRIPTS if tree == REPO else tree / 'scripts/parsers'
        proc = subprocess.run([interpreter, str(folder / script)] + list(args),
                              input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              cwd=tmp, env=dict(os.environ, ECCE_HOME=str(tree)), timeout=60)
        files = {str(p.relative_to(work)): p.read_bytes().hex()
                 for p in sorted(work.rglob('*')) if p.is_file()}
        stdout = proc.stdout
        if script.startswith('gaussian-'):
            # The SCF iterations per step came after the Perl (#706); cases.py has them.
            # Other scripts share this function and have them in their answers.
            stdout = re.sub(rb'key: SCF(?:ITER|CONV)VEC\n(?:.*\n)*?END\n', b'', stdout)
        return dict(stdout=stdout.hex(), stderr=proc.stderr.hex(), rc=proc.returncode, files=files)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--capture', type=Path)
    ap.add_argument('--artifacts', type=Path)
    ap.add_argument('--golden', type=Path, default=GOLDEN)
    args = ap.parse_args()
    expected = {} if args.capture else json.loads(args.golden.read_text(encoding='utf-8'))
    actual = {}
    failures = []
    for name, script, argv, data, initial in inputs():
        assert name not in actual, name
        result = run(args.capture.resolve() if args.capture else REPO,
                     'perl' if args.capture else sys.executable, script, argv, data, initial)
        actual[name] = result
        if args.artifacts:
            target = args.artifacts / name
            target.mkdir(parents=True, exist_ok=True)
            (target / 'input').write_bytes(data)
            for stream in ('stdout', 'stderr'):
                (target / stream).write_bytes(bytes.fromhex(result[stream]))
            (target / 'rc').write_text(str(result['rc']) + '\n', encoding='ascii')
            (target / 'files.json').write_text(json.dumps(result['files'], sort_keys=True) + '\n', encoding='ascii')
            for filename, body in result['files'].items():
                sidefile = target / 'sidefiles' / filename
                sidefile.parent.mkdir(parents=True, exist_ok=True)
                sidefile.write_bytes(bytes.fromhex(body))
        if not args.capture and result != expected.get(name):
            failures.append(name)
            print('FAIL ' + name)
    assert actual, 'empty run'
    if args.capture:
        args.golden.write_text(json.dumps(actual, sort_keys=True, indent=2) + '\n', encoding='ascii')
        print('PASS captured {} original-Perl cases'.format(len(actual)))
    else:
        assert set(actual) == set(expected), 'case set changed'
        assert not failures, '{} byte mismatches'.format(len(failures))
        for script in NAMES:
            assert actual['clean-' + script] == actual['decoy-' + script], script + ': decoy changed clean output'
        print('PASS {} cases: stdout, stderr, rc, every written file; clean/decoy pairs identical'.format(len(actual)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
