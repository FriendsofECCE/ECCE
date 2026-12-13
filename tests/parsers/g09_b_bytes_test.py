#!/usr/bin/env python3
"""G09 part B byte contracts, captured only from the original Perl.

--capture TREE writes the golden using TREE/scripts/parsers with Perl.
--artifacts DIR retains input, stdout, stderr, rc and every written file.
Reuse the G16 mutation corpora because these versions share table layouts.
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
import g16_a_bytes_test as a
import g16_b_port_test as b
import g16_c_bytes_test as c

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SCRIPTS = REPO / 'scripts/parsers'
GOLDEN = HERE / 'expected/g09-b-bytes.json'
NAMES = tuple('launchpp mo mulliken null octapole orbocc quadpole rmsdp '
              'shieldtensor solv solvmodel symmetry thermo vib'.split())
ARGS = ['.', 'GeoVib', 'SCF', 'RHF', '0']
VARIANTS = (("nbsp", b'\xc2\xa0'), ("digit", b'\xd9\xa3'), ("word", b'\xc3\x85'),
            ("overflow", b'*****'), ("prefix", b'3x'), ("empty", b''), ("stray", b'\xff'))
FIXTURES = ('h2o_optfreq.log', 'h2o_smd.log', 'octane_pcm.log', 'h2o_freq_thermo.log',
            'h2o_nmr.log', 'co_freq.log', 'oh_uhf.log', 'co_pop_all.log',
            'h2o_anharm.log', 'h2o_scan_mos.log', 'hcn_irc.log', 'h2co_nosymm_opt.log')
VIB_CASE_PREFIXES = ('vib-', 'empty-vib', 'no-final-lf-', 'clean-gaussian-16.vib',
                     'decoy-gaussian-16.vib', 'g16-co-freq-', 'g16-h2o-anharm-',
                     'g16-h2o-freq-thermo-', 'g16-h2o-optfreq-',
                     'g16-h2o-pop-charges-', 'g16-h2o-smd-', 'g16-hcn-irc-',
                     'workflow-reactant-')


def real_cases():
    desc = read_desc(str(SCRIPTS / 'gaussian-09.desc'))
    sources = [('fixture-' + name, HERE / 'fixtures/gaussian-16' / name) for name in FIXTURES]
    sources += [('jobstore-n2', REPO / 'tests/jobstore/fixtures/N2-1/g16.g16out')]
    sources += [('workflow-' + name, REPO / ('data/client/examples/workflows/sn2-cl-ch3br/'
                'g16-%s/sn2_%s.out' % (name, name))) for name in ('scan', 'irc', 'reactant')]
    counts = dict.fromkeys(NAMES, 0)
    with tempfile.TemporaryDirectory(prefix='g09-replay-') as tmp:
        for label, source in sources:
            # Latin1 transports bytes reversibly through the replayer's text API.
            feed = Path(tmp) / 'feed.log'
            feed.write_text(source.read_bytes().decode('latin1'), encoding='utf-8')
            result = replay(desc, str(feed))
            for block in result.blocks:
                name = (block.entry.script or '').replace('gaussian-09.', '')
                if block.delivered and name in NAMES:
                    counts[name] += 1
                    yield ('real/' + label + '/%d-' % block.begin_line + name,
                           name, block.text.encode('latin1'), ARGS, {})
        # G09's old Mulliken Begin does not match G16's newer wording.
        # Use the G16 selector for the same unaltered real atomic-charge rows.
        result = replay(read_desc(str(SCRIPTS / 'gaussian-16.desc')),
                        str(HERE / 'fixtures/gaussian-16/h2o_optfreq.log'))
        for block in result.blocks:
            if block.delivered and block.entry.script == 'gaussian-16.mulliken':
                counts['mulliken'] += 1
                yield ('real/g16-selector/%d-mulliken' % block.begin_line, 'mulliken',
                       block.text.encode('utf-8'), ARGS, {})
    # File=fort.7 delivers the entire auxiliary file, without Begin/Skip cuts.
    assert any(e.script == 'gaussian-09.mo' and e.rules.get('file') == 'fort.7'
               for e in desc.entries)
    for name in ('h2o_mo_popfull.fort7', 'h2o_scan_mos.fort7', 'hcn_irc_mo.fort7',
                 'nh3_opt_nopopfull.fort7'):
        counts['mo'] += 1
        yield 'real/' + name, 'mo', (HERE / 'fixtures/gaussian-16' / name).read_bytes(), ARGS, {}
    for nodes, procs in ((b'1', b'1'), (b'1', b'3'), (b'2', b'3')):
        counts['launchpp'] += 1
        param = b'inputFile: deck.gjf\nnumNodes: ' + nodes + b'\nnumProcs: ' + procs + b'\n'
        yield ('real/launch-' + nodes.decode() + '-' + procs.decode(), 'launchpp', b'',
               ['-p', 'postParams'], {'postParams': param,
                'deck.gjf': (HERE / 'fixtures/gaussian-16/h2o_anharm.gjf').read_bytes()})
    assert all(counts.values()), 'real corpus missed: %r' % counts


def crafted_cases():
    # Each token and each leading/separating whitespace site gets all seven
    # mutations individually, so a failed header cannot conceal a later site.
    seeds = {name: a.SEEDS[name] for name in NAMES if name in a.SEEDS}
    seeds['solvmodel'] = b' Model : PCM.\n Atomic radii : SMD-Coulomb.\n Solvent : Water, Eps= 78.355300\n'
    seeds['solvmodel-other'] = b' Model : PCM.\n Solvent : Other, Eps= 30.0\n'
    for label, data in seeds.items():
        name = label.split('-')[0]
        yield 'site/' + label + '/clean', name, data, ARGS, {}
        for kind, pattern in (('token', rb'\S+'), ('space', rb'[ \t]+')):
            for site, m in enumerate(re.finditer(pattern, data, re.ASCII)):
                for variant, value in VARIANTS:
                    changed = data[:m.start()] + value + data[m.end():]
                    yield 'site/%s/%s-%d/%s' % (label, kind, site, variant), name, changed, ARGS, {}
        for variant, data in (('empty', b''), ('cut', data[:-1]), ('crlf', data.replace(b'\n', b'\r\n'))):
            yield 'site/' + label + '/' + variant, name, data, ARGS, {}
    for case in b.crafted_cases():
        label, name, data, args, files = case
        if name in NAMES:
            yield 'g16b/' + label, name, data, args, files
    for label, script, args, data, files in c.inputs():
        # Pin the imported real-case names too: another slice's new fixture
        # must not silently expand this Perl-anchored golden.
        if script == 'gaussian-16.vib' and label.startswith(VIB_CASE_PREFIXES):
            yield 'g16c/' + label, 'vib', data, args, files
    # G09 intentionally retains a partial last orbital and emits empty symmetry.
    # Both cases distinguish its byte contract from the newer G16 behaviour.
    yield 'g09/partial-mo', 'mo', b'(5D15.8)\n 1 Alpha MO OE= -1D+00\n 1D+00 0D+00\n 2 Alpha MO OE= 1D+00\n 3x\n', ARGS, {}
    yield 'g09/generic-solvent', 'solvmodel', a.SEEDS['solvmodel'], ARGS, {}
    for variant, value in VARIANTS:
        yield 'rmsdp/runtype-' + variant, 'rmsdp', a.SEEDS['rmsdp'], ['.', os.fsdecode(value), 'SCF', 'RHF', '0'], {}
    yield 'rmsdp/no-arguments', 'rmsdp', a.SEEDS['rmsdp'], [], {}
    for option in ([], ['-v'], ['-z', '-v'], ['--', '-v'], ['-p'], ['-pabsent']):
        yield 'launch/options-' + str(len(option)) + '-' + '-'.join(option), 'launchpp', b'', option, {}
    # Ignored invalid-byte and NBSP-led decoys must leave a clean real sibling
    # verbatim; retain this explicit assertion alongside the Perl golden.
    desc = read_desc(str(SCRIPTS / 'gaussian-09.desc'))
    blocks = [block for block in replay(desc, str(HERE / 'fixtures/gaussian-16/h2o_freq_thermo.log')).blocks
              if block.delivered and block.entry.script == 'gaussian-09.thermo']
    assert len(blocks) == 1
    data = blocks[0].text.encode('utf-8')
    decoy = b'\xff\n\xc2\xa0Temperature 999.000 Kelvin. Pressure 9.00000 Atm.\n'
    yield 'decoy/clean', 'thermo', data, ARGS, {}
    yield 'decoy/stray-nbsp', 'thermo', data + decoy, ARGS, {}


def execute(case, tree, perl, artifacts):
    label, name, data, args, files = case
    with tempfile.TemporaryDirectory(prefix='g09-b-') as tmp:
        work = Path(tmp)
        parsers = work / 'scripts/parsers'
        parsers.mkdir(parents=True)
        helpers = ['pertab.pl'] if perl else ['pertab.py', 'xtb_parse.py', 'gaussian_16_parse.py']
        for filename in ['gaussian-09.' + name] + helpers:
            shutil.copyfile(str(tree / 'scripts/parsers' / filename), str(parsers / filename))
        for filename, body in files.items():
            (work / filename).write_bytes(body)
        # A stable relative script path also preserves Perl's diagnostic text.
        proc = subprocess.run(['perl' if perl else sys.executable,
                               'scripts/parsers/gaussian-09.' + name] + list(args),
                              input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              cwd=str(work), env=dict(os.environ, ECCE_HOME=str(work),
                              PYTHONDONTWRITEBYTECODE='1'), timeout=30)
        result = dict(stdout=proc.stdout, stderr=proc.stderr,
                      rc=('%d\n' % proc.returncode).encode('ascii'))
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
    ap.add_argument('--case', help='one named case; unknown names fail')
    args = ap.parse_args()
    if args.capture:
        for name in NAMES:
            assert (args.capture / 'scripts/parsers' / ('gaussian-09.' + name)).read_bytes().split(b'\n')[0].endswith(b'perl')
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
        assert len(actual) > 2000 and all(counts.values()) and all(real.values()), (len(actual), counts, real)
        assert actual['decoy/clean'] == actual['decoy/stray-nbsp'], 'decoy changed clean values'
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
