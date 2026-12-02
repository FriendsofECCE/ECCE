#!/usr/bin/env python3
"""Gaussian 03 part A byte contracts, anchored to original Perl.

--capture TREE writes goldens from TREE/scripts/parsers using Perl.
--artifacts DIR keeps inputs, streams, status and all side files for cmp.
"""
import argparse
import json
from pathlib import Path
import re
import sys
import tempfile

from eccejobmonitor_sim import read_desc, replay
from g16_a_bytes_test import SEEDS, MUTATIONS
from g16_c_bytes_test import inputs as g16_inputs, run

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
NAMES = ('cpusec db deltae dipole egrad egradvec energy esp fermicon '
         'geomtrace geomtrace-input hexpole').split()
GOLDEN = HERE / 'expected/g03-a-bytes.json'
FIXTURES = (
    'co_freq.log', 'h2o_optfreq.log', 'h2o_smd.log', 'octane_pcm.log',
    'hcl_ccpvtz_gfinput.log', 'oh_uhf.log', 'hcn_irc.log',
    'h2o2_dihedral_scan.log', 'h2co_tddft.log', 'h2o_freq_thermo.log',
)
ARGS = ('.', 'GeoVib', 'SCF', 'RHF', '0')


def inputs():
    counts = dict.fromkeys(NAMES, 0)
    sources = [(HERE / 'fixtures/gaussian-16' / name, 'GeoVib') for name in FIXTURES]
    sources += [(REPO / source, rt) for source, rt in (
        ('tests/jobstore/fixtures/N2-1/g16.g16out', 'Energy'),
        ('tests/data/g16_water_dimer_counterpoise.txt', 'Energy'),
        ('data/client/examples/workflows/sn2-cl-ch3br/g16-reactant/sn2_reactant.out', 'Geometry'),
        ('data/client/examples/workflows/sn2-cl-ch3br/g16-scan/sn2_scan.out', 'Geometry'),
        ('data/client/examples/workflows/sn2-cl-ch3br/g16-irc/sn2_irc.out', 'IRC'))]
    with tempfile.TemporaryDirectory(prefix='ecce-g03-replay-') as tmp:
        for version in ('03', '98'):
            desc = read_desc(str(REPO / 'scripts/parsers' / ('gaussian-' + version + '.desc')))
            for source, rt in sources:
                # The simulator's text API transports bytes reversibly with
                # latin1; interpretation remains in the actual parser.
                path = Path(tmp) / 'feed.log'
                path.write_text(source.read_bytes().decode('latin1'), encoding='utf-8')
                result = replay(desc, str(path))
                if result.runaway is not None:
                    print('REPLAY open legacy block:', version, source.name, result.runaway)
                for i, block in enumerate(result.blocks):
                    script = block.entry.script or ''
                    name = script.replace('gaussian-03.', '')
                    if not block.delivered or name not in NAMES:
                        continue
                    counts[name] += 1
                    label = 'real/{}/{}/{}/{}'.format(version, source.relative_to(REPO), i, name)
                    yield label, name, ('.', rt, 'SCF', 'RHF', '0'), block.text.encode('latin1')
    print('REAL .desc replay blocks: ' + json.dumps(counts, sort_keys=True))
    assert all(counts[n] for n in NAMES if n != 'esp'), counts

    seeds = {name: SEEDS[name] for name in NAMES if name in SEEDS}
    seeds['geomtrace'] = (b' 1 8 0 0.1 0.2 0.3\n 2 -1 0 0.4 0.5 0.6\n'
                          b' 3 0 0 0.7 0.8 0.9\n -----\n')
    seeds['geomtrace-input'] = seeds['geomtrace'] + b' Symmetry turned off\n'
    seeds['db'] = (b'\\HF=-1.25\\MP2=-2.5\\QCISD=3\\QCISD(T)=4\\S2=0\\S2A=0\\Polar=1,2,3,4,5,6\\HyperPolar=1,2,3\\\n'
                   b' Job cpu time: 1 days 2 hours 3 minutes 4.5 seconds\n')
    seeds['dipole-mndo'] = b' Dipole moment= 1.0 2.0 3.0\n'
    for variant, seed in sorted(seeds.items()):
        name = 'dipole' if variant == 'dipole-mndo' else variant
        argv = ('.', 'Energy', 'SCF', 'RHF', '0') if name == 'db' else ARGS
        yield variant + '/clean', name, argv, seed
        # All token positions and all whitespace runs are changed separately,
        # so rejection of an earlier field cannot hide a later numeric site.
        for kind, pattern in (('token', rb'[^\\,= \t\n]+' if name == 'db' else rb'\S+'), ('space', rb'[ \t]+')):
            for site, m in enumerate(re.finditer(pattern, seed, re.ASCII)):
                for j, value in enumerate(MUTATIONS):
                    yield ('{}/{}/{}-{}'.format(variant, kind, site, j), name, argv,
                           seed[:m.start()] + value + seed[m.end():])
        for label, data in (('empty', b''), ('cut', seed[:-1]), ('crlf', seed.replace(b'\n', b'\r\n'))):
            yield variant + '/' + label, name, argv, data
    # The archive and energy theory-selection branches share the Gaussian 16
    # grammar. Reuse its adversarial feeds, with Gaussian 03's own scripts.
    for label, script, args, data, initial in g16_inputs():
        name = script.replace('gaussian-16.', '')
        if name in ('db', 'energy') and label.startswith(('db-', 'energy-', 'empty-', 'no-final-lf-')):
            assert not initial or label == 'energy-td-flag', label
            yield 'branch/' + label, name, args, data
            # Exercise leading and intervening bytes at every energy branch.
            if name == 'energy' and label.endswith('-Geometry'):
                for j, value in enumerate(MUTATIONS):
                    yield 'leading/' + label + '/' + str(j), name, args, value + data.lstrip(b' \t')
    for name in ('geomtrace', 'geomtrace-input'):
        yield name + '/no-symmetry-marker', name, ARGS, seeds['geomtrace']
        yield name + '/empty-with-marker', name, ARGS, b' -----\n Symmetry turned off\n'
    # This fixture pair is recorded by the original Perl. The decoy's NBSP
    # is not ASCII whitespace, and its stray byte must not alter clean rows.
    for label in ('clean', 'decoy'):
        data = (HERE / 'fixtures/gaussian-03' / (label + '.out')).read_bytes()
        for name in ('geomtrace', 'geomtrace-input'):
            yield 'golden/' + name + '/' + label, name, ARGS, data


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--capture', type=Path)
    ap.add_argument('--artifacts', type=Path)
    ap.add_argument('--golden', type=Path, default=GOLDEN)
    ap.add_argument('--case', help='one named case; unknown names fail')
    args = ap.parse_args()
    tree = args.capture.resolve() if args.capture else REPO
    if args.capture:
        for name in NAMES:
            assert (tree / 'scripts/parsers' / ('gaussian-03.' + name)).read_bytes().split(b'\n', 1)[0].endswith(b'perl'), name
    actual, counts, failures = {}, dict.fromkeys(NAMES, 0), []
    expected = {} if args.capture else json.loads(args.golden.read_text(encoding='ascii'))
    for label, name, argv, data in inputs():
        if args.case is not None and label != args.case:
            continue
        assert label not in actual, label
        result = run(tree, 'perl' if args.capture else sys.executable,
                     'gaussian-03.' + name, argv, data, {})
        actual[label] = result
        counts[name] += 1
        if args.artifacts:
            target = args.artifacts / label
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
        if not args.capture and result != expected.get(label):
            failures.append(label)
            if len(failures) <= 20:
                print('FAIL', label, '\nexpected', expected.get(label), '\nactual', result)
    assert actual, 'empty run: unknown case'
    if args.case is None:
        assert all(counts.values()), counts
        for name in ('geomtrace', 'geomtrace-input'):
            assert actual['golden/' + name + '/clean'] == actual['golden/' + name + '/decoy'], name
    else:
        expected = {k: v for k, v in expected.items() if k == args.case}
    if args.capture:
        args.golden.write_text(json.dumps(actual, sort_keys=True, indent=1) + '\n', encoding='ascii')
        print('CAPTURE original Perl: {} cases'.format(len(actual)))
    else:
        assert set(actual) == set(expected), 'case set differs from Perl golden'
        assert not failures, '{} byte-contract failures'.format(len(failures))
        print('PASS {} cases: stdout, stderr, rc, every written file; clean/decoy identical'.format(len(actual)))
    for name, count in sorted(counts.items()):
        if not count:
            continue
        print('{} {}: {} cases'.format('CAPTURE' if args.capture else 'PASS', name, count))
    return 0


if __name__ == '__main__':
    sys.exit(main())
