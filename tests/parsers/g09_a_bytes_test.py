#!/usr/bin/env python3
"""Gaussian 09 part A byte contracts, captured only from original Perl.

--capture TREE writes a golden from TREE/scripts/parsers. --artifacts DIR
retains framed stdout, stderr, rc and side-file records per script for cmp.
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
from cases import CASES
from g16_a_bytes_test import SEEDS as G16_SEEDS, MUTATIONS

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SCRIPTS = REPO / 'scripts/parsers'
NAMES = 'cpusec db deltae dipole egrad egradvec energy esp fermicon geomtrace geomtrace-input hexpole ke'.split()
GOLDEN = HERE / 'expected/g09-a-bytes.json'
ARGS = ['.', 'GeoVib', 'SCF', 'RHF', '0']
# Pin the real corpus; additions for other slices must not change this golden.
LOGS = ('h2o_optfreq.log', 'h2o_smd.log', 'octane_pcm.log', 'oh_uhf.log',
        'hcn_irc.log', 'h2o2_dihedral_scan.log', 'h2co_tddft.log',
        'h2o_freq_thermo.log', 'h2o_nmr.log', 'h2o_ccsdt.log',
        'h2co_nosymm_opt.log', 'nh3_dummy_zmat_opt.log')


def real_inputs():
    desc = read_desc(str(SCRIPTS / 'gaussian-09.desc'))
    fixture_args = {Path(c['fixture']).name: c['parse_args']
                    for c in CASES if c['desc'] == 'gaussian-16.desc'}
    fixture_args.update({'h2co_nosymm_opt.log': ('.', 'Geometry', 'DFT', 'B3LYP', '0'),
                         'nh3_dummy_zmat_opt.log': ('.', 'Geometry', 'SCF', 'RHF', '0')})
    sources = [('g16/' + f, HERE / 'fixtures/gaussian-16' / f,
                fixture_args[f]) for f in LOGS]
    sources += [('jobstore-n2', REPO / 'tests/jobstore/fixtures/N2-1/g16.g16out',
                 ['.', 'Energy', 'SCF', 'RHF', '0'])]
    sources += [('example-' + x, REPO / ('data/client/examples/workflows/sn2-cl-ch3br/g16-%s/sn2_%s.out' % (x, x)),
                 ['.', {'irc': 'IRC', 'scan': 'Geometry', 'reactant': 'GeoVib'}[x], 'DFT', 'B3LYP', '0'])
                for x in ('scan', 'irc', 'reactant')]
    sources += [('decoy/' + x, HERE / ('fixtures/gaussian-09/geomtrace_' + x + '.log'), ARGS)
                for x in ('clean', 'decoy')]
    with tempfile.TemporaryDirectory(prefix='ecce-g09-replay-') as tmp:
        for name, source, argv in sources:
            # Reversible transport around the simulator's text interface.
            path = Path(tmp) / 'feed.log'
            path.write_text(source.read_bytes().decode('latin1'), encoding='utf-8')
            result = replay(desc, str(path))
            # The retired descriptor's PCM block has no end in this fixture.
            # Keep its delivered prefix, exactly as the original monitor does.
            assert result.runaway is None or (name == 'g16/octane_pcm.log' and
                                               result.runaway.script == 'gaussian-09.solvmodel'), name
            for i, block in enumerate(result.blocks):
                script = block.entry.script or ''
                suffix = script.replace('gaussian-09.', '')
                if block.delivered and suffix in NAMES:
                    yield name + '/' + str(i) + '/' + suffix, suffix, block.text.encode('latin1'), argv


def seeds():
    for name in NAMES:
        if name in G16_SEEDS:
            yield name, 'main', G16_SEEDS[name], ARGS
    geom = b' 1 8 0 0.000 1.000 -2.000\n 2 -1 0 1.0 2.0 3.0\n 3 0 0 4.0 5.0 6.0\n -----\n'
    yield 'geomtrace', 'main', geom, ARGS
    yield 'geomtrace-input', 'keep', geom + b' Symmetry turned off\n', ARGS
    yield 'geomtrace-input', 'discard', geom + b' Framework group C2V\n', ARGS
    archive = (b'\\HF=-1.25\\MP2=-2.25\\MP3=-3.25\\MP4DQ=-4.25\\MP4SDQ=-5.25'
               b'\\MP4SDTQ=-6.25\\MP5=-7.25\\CCD=-8.25\\CCSD=-9.25\\CCSD(T)=-10.25'
               b'\\CIS=-11.25\\CISD=-12.25\\MP4D=-13.25\\QCISD=-14.25\\QCISD(T)=-15.25'
               b'\\S2=0\\S2A=0.25\\Polar=1,2,3,4,5,6\\HyperPolar=1,2,3,4,5,6,7,8,9,10\\\n'
               b' Job cpu time: 1 days 2 hours 3 minutes 4.5 seconds\n')
    yield 'db', 'main', archive, ['.', 'Energy', 'SCF', 'RHF']
    yield 'db', 'optimization', archive, ARGS
    yield 'db', 'link', b' l9999.exe\n' + archive, ARGS
    for theory in ('QCISD', 'QCISD(T)', 'qcisd(t)', 'MP2', 'MP3', 'MP4(DQ)', 'MP4(SDQ)',
                   'MP4', 'MP4(FC)', 'MP5', 'CCD', 'CCSD', 'CCSD(T)', 'CIS', 'CISD', 'DFT',
                   'CNDO', 'INDO', 'MINDO3', 'MNDO', 'AM1', 'PM3'):
        args = ['.', 'Energy', 'SE' if theory in ('CNDO', 'INDO', 'MINDO3', 'MNDO', 'AM1', 'PM3') else 'SCF', theory]
        yield 'db', 'theory-' + theory, archive, args
    branches = [(b' EUMP2 = {v}', 'MP2'), (b' EUMP3 = {v}', 'MP3'),
                (b' UMP4(DQ) = {v}', 'MP4(DQ)'), (b' UMP4(SDQ) = {v}', 'MP4(SDQ)'),
                (b' UMP4(SDTQ) = {v}', 'MP4'), (b' MP5 = {v}', 'MP5'),
                (b' ECCSD(T) = {v}', 'CCSD(T)'), (b' E(CI) = {v}', 'CISD'),
                (b' E(Cis) = {v}', 'CIS'), (b' E(CORR) = {v}', 'CCD'),
                (b' E(CORR) = {v}', 'QCISD'), (b' E(CORR) = {v}', 'CCSD'),
                (b' SCF Done: E(RHF) = {v} A.U.', 'RHF')]
    branches += [(name.encode('ascii') + b'\n Energy = {v} NIter 2', theory)
                 for name, theory in (('CNDO', 'CNDO'), ('INDO', 'INDO'), ('MINDO/3', 'MINDO3'),
                                      ('MNDO', 'MNDO'), ('AM1', 'AM1'), ('PM3', 'PM3'))]
    for i, (template, theory) in enumerate(branches):
        args = ['.', 'Geometry', 'SCF', theory]
        yield 'energy', 'branch-' + str(i), template.replace(b'{v}', b'-1.234D+02') + b'\n', args
        if theory in ('CISD', 'CCD', 'QCISD'):
            yield 'energy', 'last-' + theory, (template.replace(b'{v}', b'1D+00') + b'\n' +
                                              template.replace(b'{v}', b'2D+00') + b'\n'), args
    yield 'dipole', 'old-format', b' Dipole moment= 1.0 2.0 3.0\n', ARGS
    yield 'fermicon', 'elect-end', b' 1 H 0.1234\n Elect\n', ARGS
    yield 'geomtrace-input', 'empty-keep', b' -----\n Symmetry turned off\n', ARGS
    yield 'db', 'empty-pairs', b'\\=\\HF=\\=2\\S2=0\\\n', ARGS


def crafted_inputs():
    for name, label, seed, args in seeds():
        base = 'crafted/' + name + '/' + label
        yield base + '/clean', name, seed, args
        # All token fields, delimiter sites and row prefixes are changed one
        # at a time: an earlier rejected field cannot hide a later value.
        if label.startswith('theory-') or label in ('optimization', 'link'):
            continue
        pattern = rb'[^\s\\,=]+' if name == 'db' else rb'\S+'
        for site, m in enumerate(re.finditer(pattern, seed, re.ASCII)):
            for v, value in enumerate(MUTATIONS):
                yield base + '/token-%d-%d' % (site, v), name, seed[:m.start()] + value + seed[m.end():], args
        for site, m in enumerate(re.finditer(rb'[^\S\n]+|[\\,=]', seed, re.ASCII)):
            for v, value in enumerate(MUTATIONS):
                yield base + '/separator-%d-%d' % (site, v), name, seed[:m.start()] + value + seed[m.end():], args
        lines = seed.splitlines(keepends=True)
        for site, line in enumerate(lines):
            for v, value in enumerate(MUTATIONS):
                data = b''.join(lines[:site] + [value + line.lstrip(b' \t\r\f\v')] + lines[site + 1:])
                yield base + '/leading-%d-%d' % (site, v), name, data, args
        for tag, data in (('empty', b''), ('cut', seed[:-1]), ('cr', seed.replace(b'\n', b'\r\n'))):
            yield base + '/' + tag, name, data, args
    for name in ('deltae', 'egrad', 'energy', 'db'):
        seed = (G16_SEEDS.get(name) or b' SCF Done: E(RHF) = -1.25 A.U.\n')
        for rt in ('Energy', 'GeoVib', 'Geometry', 'Transition State', 'IRC', 'geovib'):
            yield 'runtype/' + name + '/' + rt, name, seed, ['.', rt, 'SCF', 'RHF']

    for name in ('deltae', 'egrad'):
        for argv in ([], ['.']):
            yield 'argv/' + name + '/' + str(len(argv)), name, b'', argv


def invoke(tree, name, data, args):
    path = tree / 'scripts/parsers' / ('gaussian-09.' + name)
    perl = path.read_bytes().split(b'\n', 1)[0].endswith(b'perl')
    with tempfile.TemporaryDirectory(prefix='ecce-g09-case-') as tmp:
        work = Path(tmp)
        proc = subprocess.run(['perl' if perl else sys.executable, str(path)] + list(args),
                              input=data, cwd=tmp, env=dict(os.environ, ECCE_HOME=str(tree),
                              PYTHONDONTWRITEBYTECODE='1'), stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, timeout=30)
        return dict(stdout=proc.stdout.hex(), stderr=proc.stderr.hex(), rc=proc.returncode,
                    files={str(p.relative_to(work)): p.read_bytes().hex()
                           for p in sorted(work.rglob('*')) if p.is_file()})


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--capture', type=Path)
    ap.add_argument('--artifacts', type=Path)
    ap.add_argument('--golden', type=Path, default=GOLDEN)
    ap.add_argument('--case', help='one exact case; unknown names fail')
    args = ap.parse_args()
    tree = (args.capture or REPO).resolve()
    if args.capture:
        for name in NAMES:
            assert (tree / 'scripts/parsers' / ('gaussian-09.' + name)).read_bytes().startswith(b'#!/usr/bin/env perl\n')
    actual, counts, streams = {}, {}, {}
    for label, name, data, argv in list(real_inputs()) + list(crafted_inputs()):
        if args.case and args.case != label:
            continue
        assert label not in actual, label
        record = invoke(tree, name, data, argv)
        actual[label] = record
        counts[name] = counts.get(name, 0) + 1
        for field, value in record.items():
            streams.setdefault((name, field), bytearray()).extend(
                (json.dumps([label, value], sort_keys=True) + '\n').encode('ascii'))
    assert actual, 'no cases selected'
    if not args.case:
        assert set(counts) == set(NAMES), counts
        assert len(actual) > 4000, 'partial corpus'
        clean = [v for k, v in actual.items() if k.startswith('decoy/clean/')]
        decoy = [v for k, v in actual.items() if k.startswith('decoy/decoy/')]
        assert len(clean) == 1 and bytes.fromhex(clean[0]['stdout']).startswith(
            b'key: GEOMTRACE\nsize:\n1 3 3\n'), 'clean fixture emitted no three-atom geometry'
        assert clean == decoy, 'decoy changed clean sibling values'
    if args.artifacts:
        args.artifacts.mkdir(parents=True, exist_ok=True)
        for (name, field), stream in streams.items():
            (args.artifacts / (name + '.' + field)).write_bytes(stream)
    if args.capture:
        args.golden.write_text(json.dumps(actual, sort_keys=True, indent=1) + '\n', encoding='utf-8')
        print('CAPTURE original Perl: %d cases' % len(actual))
    else:
        expected = json.loads(args.golden.read_text(encoding='utf-8'))
        if args.case:
            expected = {k: v for k, v in expected.items() if k == args.case}
        assert set(expected) == set(actual), 'case set differs from Perl golden'
        failed = [k for k in actual if actual[k] != expected[k]]
        for k in failed[:20]:
            print('FAIL', k, '\nexpected', expected[k], '\nactual', actual[k])
        assert not failed, '%d byte contracts differ' % len(failed)
        print('PASS %d cases: stdout, stderr, rc, every written file match original Perl' % len(actual))
    for name in sorted(counts):
        print('%s %s: %d cases' % ('CAPTURE' if args.capture else 'PASS', name, counts[name]), flush=True)


if __name__ == '__main__':
    main()
