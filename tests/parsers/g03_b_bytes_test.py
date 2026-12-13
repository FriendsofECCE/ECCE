#!/usr/bin/env python3
"""G03 part B byte contracts, captured only from original Perl.

--capture-perl TREE writes the digest golden; --artifacts DIR keeps every
stream, return code and side file for independent cmp/sha256sum checks.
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
import g16_a_bytes_test as part_a
import g16_b_port_test as part_b
import g16_c_bytes_test as part_c

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SCRIPTS = REPO / 'scripts/parsers'
NAMES = tuple('ke launchpp mo mulliken null octapole orbocc quadpole rmsdp shieldtensor symmetry vib'.split())
GOLDEN = HERE / 'expected/g03-b-bytes.json'
ARGS = ['.', 'GeoVib', 'SCF', 'RHF', '0']
VARIANTS = part_b.VARIANTS


def real_cases():
    desc = read_desc(str(SCRIPTS / 'gaussian-03.desc'))
    logs = ('h2o_optfreq.log', 'co_freq.log', 'h2o_nmr.log', 'oh_uhf.log',
            'h2o_anharm.log', 'h2o_scan_mos.log', 'hcn_irc.log',
            'h2o2_dihedral_scan.log', 'co_pop_all.log', 'h2co_nosymm_opt.log')
    sources = [('fixtures/gaussian-16/' + name, HERE / 'fixtures/gaussian-16' / name) for name in logs]
    sources += [('jobstore-n2', REPO / 'tests/jobstore/fixtures/N2-1/g16.g16out'),
                ('example-sn2-scan', REPO / 'data/client/examples/workflows/sn2-cl-ch3br/g16-scan/sn2_scan.out')]
    counts = dict.fromkeys(NAMES, 0)
    for label, source in sources:
        for block in replay(desc, str(source)).blocks:
            name = block.entry.script.replace('gaussian-03.', '')
            if block.delivered and name in NAMES:
                counts[name] += 1
                yield 'real/' + label + '/' + str(block.begin_line) + '/' + name, name, block.text.encode('utf-8'), ARGS, {}
    # The current logs spell this header differently. The G16 descriptor
    # supplies the same two-line skip and Mulliken row stream to the G03 reader.
    current_desc = read_desc(str(SCRIPTS / 'gaussian-16.desc'))
    for label, source in sources:
        for block in replay(current_desc, str(source)).blocks:
            if block.delivered and block.entry.script == 'gaussian-16.mulliken':
                counts['mulliken'] += 1
                yield 'real/' + label + '/' + str(block.begin_line) + '/mulliken-g16-desc', 'mulliken', block.text.encode('utf-8'), ARGS, {}
    for name in ('h2o_mo_popfull.fort7', 'h2o_scan_mos.fort7', 'hcn_irc_mo.fort7', 'nh3_opt_nopopfull.fort7'):
        counts['mo'] += 1
        yield 'real/' + name, 'mo', (HERE / 'fixtures/gaussian-16' / name).read_bytes(), ARGS, {}
    # The launch preprocessor receives a parameter file and a generated deck.
    for nodes, procs in ((b'1', b'1'), (b'1', b'3'), (b'2', b'3')):
        counts['launchpp'] += 1
        yield ('deck/launch-' + nodes.decode() + '-' + procs.decode(), 'launchpp', b'', ['-p', 'postParams'],
               {'postParams': b'inputFile: deck.gjf\nnumNodes: ' + nodes + b'\nnumProcs: ' + procs + b'\n',
                'deck.gjf': (HERE / 'fixtures/gaussian-16/h2o_anharm.gjf').read_bytes()})
    assert all(counts.values()), counts


def crafted_cases():
    # Reuse the sibling ports' site definitions, retaining G03's own semantics.
    for label, name, data, rt, files in part_a.adversarial():
        if name in NAMES:
            yield 'a/' + label, name, data, ['.', rt, 'SCF', 'RHF', '0'], files
    for case in part_b.crafted_cases():
        if case[1] in NAMES:
            yield ('b/' + case[0],) + case[1:]
    for label, script, args, data, files in part_c.inputs():
        if script == 'gaussian-16.vib' and label.startswith(('vib-', 'empty-vib', 'no-final-lf-')):
            yield 'c/' + label, 'vib', data, list(args), files
    # Mutate every token, whitespace run and leading byte separately in each
    # B seed. A single rejected header cannot hide later numeric/regex sites.
    seeds = {}
    for name, site, data, token, args, files in part_b.sites():
        if name in NAMES:
            seeds.setdefault((name, data, tuple(args), tuple(sorted(files.items()))), None)
    for i, (name, data, args, files) in enumerate(seeds):
        for j, match in enumerate(re.finditer(rb'\S+|[ \t]+', data, re.ASCII)):
            for variant, value in VARIANTS:
                changed = data[:match.start()] + value + data[match.end():]
                initial = dict(files)
                if name == 'launchpp':
                    initial['deck.gjf' if b'%nproc' in data else 'postParams'] = changed
                    changed = b''
                yield 'tokens/%s/%d/%d/%s' % (name, i, j, variant), name, changed, list(args), initial
    for script in NAMES:
        if script != 'launchpp':
            yield 'empty/' + script, script, b'', ARGS, {}
    for variant, token in VARIANTS:
        yield 'runtype/' + variant, 'rmsdp', part_a.SEEDS['rmsdp'], ['.', os.fsdecode(token), 'SCF', 'RHF'], {}
    for name in ('clean', 'decoy'):
        yield 'decoy/' + name, 'orbocc', (HERE / 'fixtures/gaussian-03' / (name + '-orbocc.out')).read_bytes(), ARGS, {}
    for args in (['-v'], ['-p', 'absent'], ['-p', 'postParams'], ['-x', '-v'], ['-pv'], ['--', '-v']):
        yield 'options/' + repr(args), 'launchpp', b'', args, {'postParams': b'inputFile: absent\n'}
    yield 'launch/colon', 'launchpp', b'', ['-p', 'postParams'], {'postParams': b'inputFile: deck:ignored\nnumNodes: 1\nnumProcs: 1\n', 'deck': b'# HF\n'}
    yield 'launch/inconsistent', 'launchpp', b'', ['-p', 'postParams'], {'postParams': b'inputFile: deck\nnumNodes: 2\nnumProcs: 1\n', 'deck': b'# HF\n'}


def execute(case, tree, perl, artifacts):
    label, script, data, args, files = case
    with tempfile.TemporaryDirectory(prefix='g03-b-') as tmp:
        work = Path(tmp)
        parsers = work / 'scripts/parsers'
        parsers.mkdir(parents=True)
        source = tree / 'scripts/parsers'
        helpers = ['pertab.pl'] if perl else ['pertab.py', 'xtb_parse.py', 'gaussian_16_parse.py']
        for filename in ['gaussian-03.' + script] + helpers:
            shutil.copyfile(str(source / filename), str(parsers / filename))
        for filename, body in files.items():
            (work / filename).write_bytes(body)
        command = ['perl' if perl else sys.executable, 'scripts/parsers/gaussian-03.' + script] + list(args)
        proc = subprocess.run(command, input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              cwd=str(work), env=dict(os.environ, ECCE_HOME=str(work), PYTHONDONTWRITEBYTECODE='1'), timeout=30)
        result = {'stdout': proc.stdout, 'stderr': proc.stderr, 'rc': ('%d\n' % proc.returncode).encode('ascii')}
        result.update({'files/' + p.name: p.read_bytes() for p in work.iterdir() if p.is_file()})
        if artifacts:
            target = artifacts / label
            target.mkdir(parents=True, exist_ok=True)
            (target / 'stdin').write_bytes(data)
            for filename, body in result.items():
                path = target / filename
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(body)
        return {key: hashlib.sha256(body).hexdigest() for key, body in sorted(result.items())}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--capture-perl', type=Path)
    ap.add_argument('--artifacts', type=Path, default=os.environ.get('ECCE_G03_B_ARTIFACTS'))
    ap.add_argument('--golden', type=Path, default=GOLDEN)
    ap.add_argument('--case')
    args = ap.parse_args()
    cases = list(real_cases()) + list(crafted_cases())
    assert len(cases) > 2000 and len({c[0] for c in cases}) == len(cases), 'empty, partial or duplicate corpus'
    if args.case:
        cases = [c for c in cases if c[0] == args.case]
    assert cases, 'no cases selected'
    if args.capture_perl:
        for name in NAMES:
            assert (args.capture_perl / 'scripts/parsers' / ('gaussian-03.' + name)).read_bytes().split(b'\n', 1)[0].endswith(b'perl'), name
    actual, counts = {}, {}
    for case in cases:
        actual[case[0]] = execute(case, args.capture_perl or REPO, bool(args.capture_perl), args.artifacts)
        counts[case[1]] = counts.get(case[1], 0) + 1
    if args.capture_perl:
        args.golden.write_text(json.dumps(actual, sort_keys=True, indent=2) + '\n', encoding='ascii')
        print('PASS: captured %d cases from original Perl' % len(actual))
    else:
        expected = json.loads(args.golden.read_text(encoding='ascii'))
        if args.case:
            expected = {k: v for k, v in expected.items() if k == args.case}
        failed = [name for name in sorted(set(actual) | set(expected)) if actual.get(name) != expected.get(name)]
        for name in failed[:30]:
            print('FAIL:', name, 'expected', expected.get(name), 'got', actual.get(name))
        assert not failed, '%d byte contracts differ' % len(failed)
        if not args.case:
            assert actual['decoy/clean'] == actual['decoy/decoy'], 'decoy changed clean values'
        print('PASS: %d Perl-anchored byte contracts (stdout, stderr, rc, every file)' % len(actual))
    for name, count in sorted(counts.items()):
        print('%s: %d cases' % (name, count))


if __name__ == '__main__':
    main()
