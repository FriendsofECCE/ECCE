#!/usr/bin/env python3
"""Retired parser byte contracts. --capture TREE uses original Perl only.

--artifacts DIR retains stdin, stdout, stderr, status and every side file.
Each token and whitespace site is mutated independently to expose masking.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

from eccejobmonitor_sim import read_desc, replay

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
GOLDEN = HERE / 'expected/retired-bytes.json'
NAMES = tuple('gamess-uk.dipole gamess-uk.geomprop gamess-uk.launchpp gamess-uk.mulliken gamess-uk.punch gamess-uk.te gaussian-94.geomtrace gaussian-94.geomtrace-input gaussian-98.launchpp gaussian-98.mo gaussian-98.orbocc'.split())
ARGS = ['.', 'Geometry', 'SCF', 'RHF', '0']
VARIANTS = (('nbsp', b'\xc2\xa0'), ('digit', b'\xd9\xa3'), ('word', b'\xc3\x85'),
            ('overflow', b'*****'), ('prefix', b'3x'), ('empty', b''), ('stray', b'\xff'))
FIXTURES = ('h2o_optfreq.log', 'oh_uhf.log', 'co_pop_all.log', 'hcn_irc.log',
            'h2o_scan_mos.log', 'h2co_nosymm_opt.log')
SEEDS = {
    'gamess-uk.dipole': b' x a b 1.25\n y a b 2.5\n z a b 3.75\n after\n',
    'gamess-uk.geomprop': b' * H 1 1.25 2.5 3.75 1 *\n',
    'gamess-uk.mulliken': b' 1 2 H s 1.25 0\n condensed to atoms\n 1 H 8.0 7.5 0\n mp2\n',
    'gamess-uk.te': b' total energy = -1.25\n',
    'gaussian-94.geomtrace': b' 1 8 1.25 2.5 3.75\n 2 -1 0 0 0\n 3 1 -0.5 0 0\n -----\n',
    'gaussian-98.mo': b'(5D15.8)\n 1 Alpha OE= -1D+00\n 1D+00 0D+00\n 2 Alpha OE= 1D+00\n 0D+00 1D+00\n 1 Beta OE= -0.5D+00\n 1D+00 0D+00\n\x01\n',
    'gaussian-98.orbocc': b' Orbital Symmetries\n Alpha Orbitals\n Occupied (A1) (DLTU)\n (B1)\n Virtual (A2)\n (B2)\n Beta Orbitals\n Occupied (A1)\n Virtual (B1)\n electronic state\n Molecular Orbital Coefficients\n',
}
SEEDS['gaussian-94.geomtrace-input'] = SEEDS['gaussian-94.geomtrace'] + b' Symmetry turned off\n'


def real_cases():
    desc = read_desc(str(REPO / 'scripts/parsers/gaussian-98.desc'))
    with tempfile.TemporaryDirectory(prefix='retired-replay-') as tmp:
        sources = [HERE / 'fixtures/gaussian-16' / name for name in FIXTURES]
        sources += [REPO / name for name in (
            'tests/jobstore/fixtures/N2-1/g16.g16out',
            'data/client/examples/workflows/sn2-cl-ch3br/g16-reactant/sn2_reactant.out',
            'data/client/examples/workflows/sn2-cl-ch3br/g16-scan/sn2_scan.out',
            'data/client/examples/workflows/sn2-cl-ch3br/g16-irc/sn2_irc.out')]
        for source in sources:
            # Latin1 envelopes raw bytes reversibly through the replay text API.
            feed = Path(tmp) / 'feed.log'
            feed.write_text(source.read_bytes().decode('latin1'), encoding='utf-8')
            for i, block in enumerate(replay(desc, str(feed)).blocks):
                script = block.entry.script or ''
                if not block.delivered:
                    continue
                if script == 'gaussian-98.orbocc':
                    yield 'real/' + str(source.relative_to(REPO)) + '/%d-orbocc' % i, script, block.text.encode('latin1'), ARGS, {}
                elif script in ('gaussian-03.geomtrace', 'gaussian-03.geomtrace-input'):
                    # No G94 descriptor remains. Feed its scripts the orientation
                    # blocks selected by the legacy G98 descriptor, unaltered.
                    name = script.replace('03', '94')
                    yield 'real/' + str(source.relative_to(REPO)) + '/%d-' % i + name, name, block.text.encode('latin1'), ARGS, {}
    assert any(e.script == 'gaussian-98.mo' and e.rules.get('file') == 'fort.7' for e in desc.entries)
    for name in ('h2o_mo_popfull.fort7', 'h2o_scan_mos.fort7', 'hcn_irc_mo.fort7', 'nh3_opt_nopopfull.fort7'):
        yield 'real/' + name, 'gaussian-98.mo', (HERE / 'fixtures/gaussian-16' / name).read_bytes(), ARGS, {}
    for nodes, procs in ((b'1', b'1'), (b'1', b'3'), (b'2', b'3')):
        param = b'inputFile: deck.gjf\nnumNodes: ' + nodes + b'\nnumProcs: ' + procs + b'\n'
        yield 'real/launch-' + nodes.decode() + '-' + procs.decode(), 'gaussian-98.launchpp', b'', ['-p', 'postParams'], {'postParams': param, 'deck.gjf': (HERE / 'fixtures/gaussian-16/h2o_optfreq.gjf').read_bytes()}


def crafted_cases():
    seeds = dict(SEEDS)
    # Separate seeds reach every punch header, index and numeric coordinate.
    for kind, body in (
        ('frequency', b'block = vibrational_frequency index = 1 records = 1 unit = cm**-1\n123.5\n'),
        ('infrared', b'block = infrared_intensity index = 1 records = 1 unit = km/mol\n2.5\n'),
        ('normal', b'block = normal_coordinates index = 1 records = 1\n H 1 1.25 2.5 3.75\n'),
        ('update', b'block = update_coordinates index = 1 records = 1 unit = au\n H 1 1.25 2.5 3.75\n'),
        ('occupations', b'block = occupations records = 1 index = 1\n2.0\n'),
        ('eigenvalues', b'block = eigenvalues records = 1 index = 2\n-1.25\n'),
        ('vectors', b'block = vectors records = 1 index = 2 elements = 2 sets = 1\n 1.0 0.0\n')):
        seeds['gamess-uk.punch/' + kind] = body
    seeds['gaussian-98.orbocc/raw'] = b' Molecular Orbital Coefficients\n (A1)--O (A1)--V (DLTU)--\n O V\n O\n O O O\n O O O O\n O O O O O\n Alpha molecular\n Beta Molecular Orbital Coefficients\n O V\n DENSITY\n'
    seeds['gaussian-98.orbocc/delta'] = b' header\n (DLTU)--\n DENSITY\n'
    seeds['gaussian-98.mo/repeated-format'] = b'(5D15.8)\n(5D15.8)\n 1 Alpha OE= -1D+00\n 1D+00\n'
    for theory, text in (('MP2', b'total energy (mp2) -1.25\n'), ('UMP2', b'total energy (uhf-mp2) -2.5\n')):
        seeds['gamess-uk.te/' + theory] = text
    for label, seed in sorted(seeds.items()):
        name = label.split('/')[0]
        args = ARGS[:]
        if label.endswith(('MP2', 'UMP2')):
            args[3] = 'MP2'
        yield 'site/' + label + '/clean', name, seed, args, {}
        for kind, pattern in (('token', rb'\S+'), ('space', rb'[ \t]+')):
            for site, m in enumerate(re.finditer(pattern, seed, re.ASCII)):
                for variant, value in VARIANTS:
                    yield ('site/%s/%s-%d/%s' % (label, kind, site, variant), name,
                           seed[:m.start()] + value + seed[m.end():], args, {})
        # Explicit row-leading decoys at every line, in addition to separators.
        for site, m in enumerate(re.finditer(rb'(?m)^', seed, re.ASCII)):
            for variant, value in VARIANTS:
                yield 'leading/%s/%d/%s' % (label, site, variant), name, seed[:m.start()] + value + seed[m.start():], args, {}
        for kind, data in (('empty', b''), ('cut', seed[:-1]), ('crlf', seed.replace(b'\n', b'\r\n'))):
            yield 'site/' + label + '/' + kind, name, data, args, {}
    # Replay the crafted main output through the actual GAMESS-UK selectors.
    output = (b'molecular geometry\n' + SEEDS['gamess-uk.geomprop'] + b'molecular basis set\n'
              + b'dipole moments\n' + SEEDS['gamess-uk.dipole']
              + b'total gross population in aos\n' + SEEDS['gamess-uk.mulliken'] + b' ======\n'
              + SEEDS['gamess-uk.te'])
    desc = read_desc(str(REPO / 'scripts/parsers/gamess-uk.desc'))
    assert any(e.script == 'gamess-uk.punch' and e.rules.get('file') == 'ftn058' for e in desc.entries)
    with tempfile.TemporaryDirectory(prefix='retired-guk-replay-') as tmp:
        feed = Path(tmp) / 'feed.log'
        feed.write_text(output.decode('latin1'), encoding='utf-8')
        selected = set()
        for i, block in enumerate(replay(desc, str(feed)).blocks):
            if block.delivered:
                selected.add(block.entry.script)
                yield 'crafted-replay/%d' % i, block.entry.script, block.text.encode('latin1'), ARGS, {}
        assert selected == set('gamess-uk.geomprop gamess-uk.dipole gamess-uk.mulliken gamess-uk.te'.split()), selected
    # Launch parameter values are interpreted as numbers but printed verbatim.
    deck = b'%nproc=8\n# HF\n\nTitle\n\n0 1\nH 0 0 0\n\n'
    param = b'inputFile: deck.gjf\nnumNodes: 1\nnumProcs: 3\n ! comment\n'
    for kind, pattern in (('token', rb'[^ :!\t\n]+'), ('space', rb'[ \t]+')):
        for site, m in enumerate(re.finditer(pattern, param, re.ASCII)):
            for variant, value in VARIANTS:
                files = {'deck.gjf': deck, 'postParams': param[:m.start()] + value + param[m.end():]}
                yield 'launch/%s-%d/%s' % (kind, site, variant), 'gaussian-98.launchpp', b'', ['-p', 'postParams'], files
    for nodes, procs in ((b'2', b'1'), (b'2', b'3'), (b'1', b'1'), (b'1', b'3x'), (b'1', b'3.5')):
        files = {'deck.gjf': deck, 'postParams': b'inputFile: deck.gjf\nnumNodes: ' + nodes + b'\nnumProcs: ' + procs + b'\n'}
        yield 'launch/branch-' + nodes.decode() + '-' + procs.decode(), 'gaussian-98.launchpp', b'', ['-p', 'postParams'], files
    yield 'launch/read-only', 'gaussian-98.launchpp', b'', ['-p', 'postParams'], {'deck.gjf': deck, 'postParams': param}
    for name in ('gaussian-98.launchpp', 'gamess-uk.launchpp'):
        for i, opts in enumerate(([], ['-v'], ['-z', '-v'], ['--', '-v'], ['-p'], ['-pabsent'], ['-pv', '-v'])):
            yield 'options/' + name + '/' + str(i), name, b'', opts, {}
    for theory in ('RHF', 'UHF', 'ROHF', 'uro', 'DFT'):
        for shells in ('0', '1', '3x', '*****', '\u0663'):
            for tag in ('', '/raw'):
                yield 'occupation/' + theory + '/' + shells + tag, 'gaussian-98.orbocc', seeds['gaussian-98.orbocc' + tag], ['.', 'Energy', 'SCF', theory, shells], {}
    for rt, theory, data in (('Energy', 'RHF', b'total energy -1.25\n'), ('Geometry', 'MP2', b'total energy 2\n'), ('Geometry', 'RHF', b'total energy :\n')):
        yield 'energy/' + rt + '/' + theory + '/' + data.hex(), 'gamess-uk.te', data, ['.', rt, 'SCF', theory], {}
    for variant, value in VARIANTS:
        files = {'postParams': param, 'deck.gjf': value + b'nproc=8\n# HF\n' + value + b'\n'}
        yield 'launch/deck-first/' + variant, 'gaussian-98.launchpp', b'', ['-p', 'postParams'], files
        files = {'postParams': param, 'deck.gjf': b'%' + value + b'=8\n# HF\n'}
        yield 'launch/deck-marker/' + variant, 'gaussian-98.launchpp', b'', ['-p', 'postParams'], files
    for name in ('gaussian-94.geomtrace', 'gaussian-94.geomtrace-input'):
        for variant, value in VARIANTS:
            seed = b' 1 8 1.25 2.5 3.75\n' + value + b' 9 8 99 99 99\n -----\n Symmetry turned off\n'
            yield 'trace/row-leading/' + name + '/' + variant, name, seed, ARGS, {}
    for name in ('gaussian-94.geomtrace-input',):
        yield 'trace/no-symmetry', name, SEEDS['gaussian-94.geomtrace'], ARGS, {}
        yield 'trace/empty-with-marker', name, b' -----\n Symmetry turned off\n', ARGS, {}
    for tag in ('clean', 'decoy'):
        yield 'golden/' + tag, 'gaussian-94.geomtrace', (HERE / 'fixtures/retired' / (tag + '.out')).read_bytes(), ARGS, {}
    # Output wrapping at every period (6, 8, 10, 25), both spin indexes.
    for index in (b'1', b'2'):
        for kind in (b'occupations', b'eigenvalues'):
            data = b'block = ' + kind + b' records = 10 index = ' + index + b'\n' + b'1.0\n' * 10
            yield 'wrapping/' + kind.decode() + index.decode(), 'gamess-uk.punch', data, ARGS, {}
    yield 'wrapping/vectors', 'gamess-uk.punch', b'block = vectors records = 1 index = 1 elements = 6 sets = 8\n0\n', ARGS, {}
    yield 'wrapping/mulliken', 'gamess-uk.mulliken', b'condensed to atoms\n' + b' 1 H 8 7 0\n' * 10, ARGS, {}
    for kind in (b'vibrational_frequency', b'infrared_intensity'):
        unit = b'cm**-1' if kind == b'vibrational_frequency' else b'km/mol'
        data = (b'block = ' + kind + b' index = 1 records = 1 unit = ' + unit + b'\n10.0\n') * 10
        yield 'wrapping/' + kind.decode(), 'gamess-uk.punch', data, ARGS, {}
    yield 'punch/combined', 'gamess-uk.punch', b''.join(seeds['gamess-uk.punch/' + kind] for kind in ('frequency', 'infrared', 'normal', 'update', 'occupations', 'eigenvalues', 'vectors')), ARGS, {}
    yield 'wrapping/mo', 'gaussian-98.mo', b'(5D15.8)\n' + b''.join(b' %d Alpha OE= -1D+00\n' % i + b' 1D+00' * 8 + b'\n' for i in range(1, 13)), ARGS, {}
    yield 'wrapping/symmetry', 'gaussian-98.orbocc', b' Orbital Symmetries\n Occupied ' + b'(A1) ' * 8 + b'\n Virtual (B1)\n electronic\n Molecular Orbital Coefficients\n', ARGS, {}
    yield 'wrapping/orbocc', 'gaussian-98.orbocc', b'header\n' + b' O O O O O\n' * 5, ARGS, {}


def execute(case, tree, perl, artifacts):
    label, name, data, args, files = case
    with tempfile.TemporaryDirectory(prefix='retired-bytes-') as tmp:
        work = Path(tmp)
        parsers = work / 'scripts/parsers'
        parsers.mkdir(parents=True)
        helpers = ['pertab.pl'] if perl else ['pertab.py', 'xtb_parse.py', 'nwchem_parse.py', 'retired_parse.py']
        for filename in [name] + helpers:
            shutil.copyfile(str(tree / 'scripts/parsers' / filename), str(parsers / filename))
        for filename, body in files.items():
            (work / filename).write_bytes(body)
        if label == 'launch/read-only':
            (work / 'deck.gjf').chmod(0o444)
        proc = subprocess.run(['perl' if perl else sys.executable, 'scripts/parsers/' + name] + list(args), input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE, cwd=str(work), env=dict(os.environ, ECCE_HOME=str(work), PYTHONDONTWRITEBYTECODE='1'), timeout=30)
        result = dict(stdout=proc.stdout, stderr=proc.stderr, rc=('%d\n' % proc.returncode).encode('ascii'))
        result.update({'files/' + p.name: p.read_bytes() for p in work.iterdir() if p.is_file()})
        if artifacts:
            target = artifacts / label
            target.mkdir(parents=True, exist_ok=True)
            (target / 'stdin').write_bytes(data)
            for filename, body in result.items():
                dest = target / filename
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(body)
        return {key: hashlib.sha256(body).hexdigest() for key, body in sorted(result.items())}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--capture', type=Path)
    ap.add_argument('--golden', type=Path, default=GOLDEN)
    ap.add_argument('--artifacts', type=Path)
    ap.add_argument('--case', help='unknown names fail')
    args = ap.parse_args()
    if args.capture:
        for name in NAMES:
            assert (args.capture / 'scripts/parsers' / name).read_bytes().split(b'\n')[0].endswith(b'perl'), name
    actual, counts, real = {}, dict.fromkeys(NAMES, 0), dict.fromkeys(NAMES, 0)
    for case in list(real_cases()) + list(crafted_cases()):
        label, name = case[:2]
        if args.case and args.case != label:
            continue
        assert label not in actual, label
        actual[label] = execute(case, args.capture or REPO, bool(args.capture), args.artifacts)
        counts[name] += 1
        real[name] += label.startswith('real/')
    assert actual, 'no cases selected'
    if not args.case:
        assert len(actual) > 2000 and all(counts.values()), (len(actual), counts)
        assert actual['golden/clean'] == actual['golden/decoy'], 'decoy changed clean values'
    if args.capture:
        args.golden.write_text(json.dumps(actual, sort_keys=True, indent=2) + '\n', encoding='ascii')
        print('PASS: captured %d original-Perl byte contracts' % len(actual))
    else:
        expected = json.loads(args.golden.read_text(encoding='ascii'))
        if args.case:
            expected = {key: value for key, value in expected.items() if key == args.case}
        failures = [key for key in sorted(set(actual) | set(expected)) if actual.get(key) != expected.get(key)]
        for key in failures[:20]:
            print('FAIL:', key, 'expected', expected.get(key), 'got', actual.get(key))
        assert not failures, '%d byte contracts differ' % len(failures)
        print('PASS: %d Perl-anchored contracts: stdout, stderr, rc, every file' % len(actual))
    for name in NAMES:
        if counts[name]:
            print('%s %s: %d cases (%d real)' % ('CAPTURE' if args.capture else 'PASS', name, counts[name], real[name]))
    return 0


if __name__ == '__main__':
    sys.exit(main())
