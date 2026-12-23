#!/usr/bin/env python3
"""Perl-anchored byte/number cases for the ORCA orbital and vibration slice.

--oracle DIR --capture FILE regenerates the golden from the original scripts.
--artifacts DIR retains inputs, stdout, stderr, status and all written files.
--real also replays every checked-in ORCA output (for differential evidence).
"""
import argparse
import gzip
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from eccejobmonitor_sim import read_desc, replay

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
PARSERS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')
SCRIPTS = {'orca.' + n for n in 'mo ptmo scanmos vibfreq vibir vibram vib orbsym'.split()}
ARGS = ['.', 'GeoVib', 'Hartree Fock', 'RHF', '0']
DECOYS = [('nbsp', b'\xc2\xa0'), ('digit', b'\xd9\xa3'), ('word', b'\xc3\x85'),
          ('overflow', b'*****'), ('prefix', b'3x'), ('empty', b''), ('stray', b'\xff')]
MO = (b' 0 1\n -1.00000 2.00000\n 2.00000 0.00000\n ---- ----\n'
      b' 0O 1dxy 0.100000 0.200000\n 0O 1pz 0.300000 0.400000\n'
      b' 0O 2s 0.500000 0.600000\n')
VIB = b' 0 1\n 0 0.100000 0.200000\n 1 0.300000 0.400000\n 2 0.500000 0.600000\n'


def scan(block=MO, step=b'1', space=b' '):
    return (b'RELAXED SURFACE SCAN STEP' + space + step + b'\n'
            b'THE OPTIMIZATION HAS CONVERGED\nMOLECULAR ORBITALS\n----\n' + block +
            b'MULLIKEN POPULATION ANALYSIS\nOPTIMIZATION RUN DONE\n')


def variants(script, site, template, default):
    for label, value in [('clean', default)] + DECOYS:
        yield (script + '-' + site + '-' + label, script, template.replace(b'@', value), ARGS, {})


def crafted():
    # Each template reaches a regex operand or numeric conversion in the
    # original parser; names make the coverage auditable without line offsets.
    sites = {
        'orca.vibfreq': [('leading', b'@0: 12.34 cm**-1\n', b' '),
                        ('mode', b' @: 12.34 cm**-1\n', b'0'),
                        ('frequency', b' 0: @ cm**-1\n', b'12.34'),
                        ('separator', b' 0:@12.34 cm**-1\n', b' '),
                        ('units-space', b' 0: 12.34@cm**-1\n', b' ')],
        'orca.vibir': [('leading', b'@6: 12.34 0.00 4.50 0.01 ( 0 0 0)\n', b' '),
                      ('mode', b' @: 12.34 0.00 4.50 0.01 ( 0 0 0)\n', b'6'),
                      ('frequency', b' 6: @ 0.00 4.50 0.01 ( 0 0 0)\n', b'12.34'),
                      ('epsilon', b' 6: 12.34 @ 4.50 0.01 ( 0 0 0)\n', b'0.00'),
                      ('intensity', b' 6: 12.34 0.00 @ 0.01 ( 0 0 0)\n', b'4.50'),
                      ('t2', b' 6: 12.34 0.00 4.50 @ ( 0 0 0)\n', b'0.01'),
                      ('separator', b' 6:@12.34 0.00 4.50 0.01 ( 0 0 0)\n', b' ')],
        'orca.vibram': [('leading', b'@6: 12.34 4.50 0.01\n', b' '),
                       ('mode', b' @: 12.34 4.50 0.01\n', b'6'),
                       ('frequency', b' 6: @ 4.50 0.01\n', b'12.34'),
                       ('activity', b' 6: 12.34 @ 0.01\n', b'4.50'),
                       ('depolarization', b' 6: 12.34 4.50 @\n', b'0.01'),
                       ('separator', b' 6:@12.34 4.50 0.01\n', b' ')],
        'orca.vib': [('blank', b'@\n' + VIB, b' '),
                     ('header-leading', b'@' + VIB, b' '),
                     ('header-index', VIB.replace(b'0 1\n', b'0 @\n', 1), b'1'),
                     ('header-split', VIB.replace(b'0 1\n', b'0@1\n', 1), b' '),
                     ('row-index', VIB.replace(b' 1 0.300000', b' @ 0.300000'), b'1'),
                     ('row-leading', VIB.replace(b' 1 0.300000', b'@1 0.300000'), b' '),
                     ('row-value', VIB.replace(b'0.300000', b'@'), b'0.300000'),
                     ('row-split', VIB.replace(b'0.300000 ', b'0.300000@'), b' '),
                     ('inner-blank', VIB + b'@\n', b' '),
                     ('next-header', VIB + b' @\n 0 0.700000\n 1 0.800000\n 2 0.900000\n', b'2')],
        'orca.orbsym': [('index', b' @ 2.000 -1.000 -27.0 1-A1\n', b'0'),
                        ('leading', b'@0 2.000 -1.000 -27.0 1-A1\n', b' '),
                        ('occupation-start', b' 0 @ -1.000 -27.0 1-A1\n', b'2.000'),
                        ('ordinal', b' 0 2.000 -1.000 -27.0 @-A1\n', b'1'),
                        ('irrep', b' 0 2.000 -1.000 -27.0 1-@\n', b'A1'),
                        ('irrep-tail', b' 0 2.000 -1.000 -27.0 1-A@\n', b'1'),
                        ('trailing', b' 0 2.000 -1.000 -27.0 1-A1@\n', b' '),
                        ('spin-down', b'SPIN@DOWN ORBITALS\n 0 1.0 -1.0 -27.0 1-A"\n', b' '),
                        ('spin-up', b'SPIN@UP ORBITALS\n 0 1.0 -1.0 -27.0 1-A\'\n', b' ')],
    }
    mo_sites = [('segment-blank', b'@\n' + MO, b' '),
                ('header-leading', b'@' + MO, b' '),
                ('header-index', MO.replace(b'0 1\n', b'0 @\n', 1), b'1'),
                ('header-split', MO.replace(b'0 1\n', b'0@1\n', 1), b' '),
                ('energy', MO.replace(b'-1.00000', b'@'), b'-1.00000'),
                ('occupation', MO.replace(b'2.00000 0.00000', b'@ 0.00000'), b'2.00000'),
                ('atom-index', MO.replace(b'0O 1dxy', b'@O 1dxy'), b'0'),
                ('element', MO.replace(b'0O 1dxy', b'0@ 1dxy'), b'O'),
                ('ao-label', MO.replace(b'1dxy', b'@'), b'1dxy'),
                ('ao-prefix', MO.replace(b'1dxy', b'@dxy'), b'1'),
                ('row-leading', MO.replace(b' 0O 1dxy', b'@0O 1dxy'), b' '),
                ('row-separator', MO.replace(b'0O 1dxy', b'0O@1dxy'), b' '),
                ('coefficient', MO.replace(b'0.100000', b'@'), b'0.100000'),
                ('coefficient-split', MO.replace(b'0.100000 ', b'0.100000@'), b' '),
                ('fixed-tail', MO.replace(b'0.100000 0.200000', b'0.1000000.@'), b'200000')]
    sites['orca.mo'] = sites['orca.ptmo'] = mo_sites
    for script, entries in sites.items():
        for site, template, default in entries:
            yield from variants(script, site, template, default)
    for label, value in [('clean', b' ')] + DECOYS:
        yield ('orca.mo-fixed-decimals-' + label, 'orca.mo',
               MO.replace(b'0.100000 0.200000', b'0.1000000.200000' + value), ARGS, {})
    for site, template, default in [('step', scan(step=b'@'), b'1'),
                                    ('step-space', scan(space=b'@'), b' '),
                                    ('coefficient', scan(MO.replace(b'0.100000', b'@')), b'0.100000')]:
        yield from variants('orca.scanmos', site, template, default)
    for name, data in [('two-spins', MO + b'\n' + MO), ('bare-cr', MO.replace(b'\n', b'\r')),
                       ('fixed-positive', MO.replace(b'0.100000 0.200000', b'11.344124150.444498'))]:
        for script in ('orca.mo', 'orca.ptmo'):
            yield (script + '-' + name, script, data, ARGS, {})
    for script in ('orca.mo', 'orca.ptmo', 'orca.scanmos'):
        for label, value in [('clean', b'Geo')] + DECOYS:
            argv = list(ARGS)
            argv[1] = value.decode('utf-8', 'replace')
            yield (script + '-runtype-' + label, script,
                   scan() if script == 'orca.scanmos' else MO, argv, {})
    for value in (b'1e999', b'-1e999'):
        yield ('orca.vib-exponent-' + value.decode(), 'orca.vib',
               VIB.replace(b'0.300000', value), ARGS, {})
    for name, data in [('missing-done', scan().replace(b'OPTIMIZATION RUN DONE', b'')),
                       ('missing-final', scan().replace(b'THE OPTIMIZATION HAS CONVERGED', b'')),
                       ('unfinished-block', scan().replace(b'MULLIKEN POPULATION ANALYSIS', b'')),
                       ('noncontiguous', scan() + scan(step=b'3')),
                       ('two-points', scan() + scan(step=b'2'))]:
        yield ('orca.scanmos-' + name, 'orca.scanmos', data, ARGS, {})
    for site, param, deck, default in [
            ('procs', b'inputFile: deck.inp\nnumProcs: @\n', b'! HF\n', b'3'),
            ('comment-space', b'inputFile: deck.inp\nnumProcs: 3@! comment\n', b'! HF\n', b' '),
            ('key-strip', b'inputFile: deck.inp\n@numProcs: 3\n', b'! HF\n', b' '),
            ('key-tail', b'inputFile: deck.inp\nnumProcs@: 3\n', b'! HF\n', b' '),
            ('value-strip', b'inputFile: deck.inp\nnumProcs: @3\n', b'! HF\n', b' '),
            ('value-tail', b'inputFile: deck.inp\nnumProcs: 3@\n', b'! HF\n', b' '),
            ('pal-leading', b'inputFile: deck.inp\nnumProcs: 3\n', b'@%pal nprocs 2 end\n! HF\n', b' '),
            ('pal-boundary', b'inputFile: deck.inp\nnumProcs: 3\n', b'%pal@nprocs 2 end\n! HF\n', b' '),
            ('pal-serial', b'inputFile: deck.inp\nnumProcs: 1\n', b'@%PAL nprocs 2 end\n! HF\n', b' ')]:
        for label, value in [('clean', default)] + DECOYS:
            yield ('orca.launchpp-' + site + '-' + label, 'orca.launchpp', b'', ['-p', 'postParams'],
                   {'postParams': param.replace(b'@', value), 'deck.inp': deck.replace(b'@', value)})
    for procs in (b'0', b'-2', b'1', b'2', b'3.5', b'03', b'2e1'):
        yield ('orca.launchpp-number-' + procs.decode(), 'orca.launchpp', b'', ['-p', 'postParams'],
               {'postParams': b'inputFile: deck.inp\nnumProcs: ' + procs + b'\n',
                'deck.inp': b'%pal nprocs 9 end\n! HF\n'})
    yield ('orca.launchpp-version', 'orca.launchpp', b'', ['-v'], {})
    for flags in (['-pdeck.params'], ['-xp', 'deck.params'], ['-p', 'deck.params', '--'],
                  ['--', '-p', 'deck.params']):
        yield ('orca.launchpp-options-' + str(len(flags)) + '-'.join(flags), 'orca.launchpp',
               b'', flags, {'deck.params': b'inputFile: C:deck.inp\nnumProcs: 3\n',
                            'C:deck.inp': b'! HF\n'})


def real_cases(all_outputs=False):
    desc = read_desc(str(PARSERS / 'orca.desc'))
    fixtures = sorted((HERE / 'fixtures/orca').glob('*.out')) if all_outputs else [
        HERE / 'fixtures/orca' / n for n in
        ('h2o_freq_raman.out', 'h2o_sym.out', 'oh_uhf.out', 'hcn_irc_mos.out', 'h2_scan_mos.out')]
    if all_outputs:
        fixtures += sorted((REPO / 'tests/jobstore').rglob('*.orcaout'))
        fixtures += sorted((REPO / 'data/client/examples').rglob('*orca*/*.out.gz'))
        fixtures += [REPO / 'tests/apps/fixtures/calc-water-orca-nbo/Outputs/orca.orcaout']
    for fixture_no, fixture in enumerate(fixtures):
        for decoy in ([False] if all_outputs else [False, True]):
            raw = gzip.decompress(fixture.read_bytes()) if fixture.suffix == '.gz' else fixture.read_bytes()
            if decoy:
                # These decoys cannot be confused with an ASCII row or header;
                # even the invalid byte must leave the clean values untouched.
                lines = raw.splitlines(True)
                for i, line in enumerate(lines):
                    if b'cm**-1' in line and b':' in line and line.lstrip(b' ').startswith(b'0:'):
                        lines.insert(i, b'\xc2\xa0' + line.lstrip(b' ') + b'\xff\n')
                        break
                raw = b''.join(lines)
            with tempfile.TemporaryDirectory(prefix='ecce-orca-replay-') as scratch:
                path = Path(scratch, 'output')
                path.write_bytes(raw)
                result = replay(desc, str(path))
            # Numbered among the blocks of these scripts: a new entry in orca.desc must not shift them.
            wanted = [b for b in result.blocks if b.delivered and b.entry.script in SCRIPTS]
            for i, block in enumerate(wanted):
                data = block.text.encode('utf-8').replace(b'\xef\xbf\xbd', b'\xff')
                name = 'real-{}-{}-{}-{}'.format(fixture_no, fixture.stem, i, 'decoy' if decoy else 'clean')
                yield (name, block.entry.script, data, ARGS, {})
            # File= entries are handed the whole file after stream parsing.
            yield ('real-{}-scanmos-{}'.format(fixture_no, decoy), 'orca.scanmos', raw, ARGS, {})
    if not all_outputs:
        yield ('real-launch', 'orca.launchpp', b'', ['-p', 'postParams'],
               {'postParams': b'inputFile: deck.inp\nnumProcs: 3\n',
                'deck.inp': (HERE / 'fixtures/orca/h2_scan_mos.inp').read_bytes()})


def run_case(case, scripts, oracle=False, artifacts=None):
    name, script, data, args, files = case
    with tempfile.TemporaryDirectory(prefix='ecce-orca-c-') as scratch:
        work = Path(scratch)
        for path, value in files.items():
            (work / path).write_bytes(value)
        proc = subprocess.run(['perl' if oracle else sys.executable, str(scripts / script)] + args,
                              input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE, cwd=scratch)
        written = {p.name: p.read_bytes().hex() for p in sorted(work.iterdir())}
        result = dict(stdout=proc.stdout.hex(), stderr=proc.stderr.hex(), rc=proc.returncode, files=written)
        if artifacts:
            target = artifacts / name
            target.mkdir(parents=True, exist_ok=True)
            (target / 'input').write_bytes(data)
            (target / 'stdout').write_bytes(proc.stdout)
            (target / 'stderr').write_bytes(proc.stderr)
            (target / 'rc').write_text(str(proc.returncode) + '\n')
            for path, value in written.items():
                (target / ('file-' + path)).write_bytes(bytes.fromhex(value))
        return result


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--oracle', type=Path)
    ap.add_argument('--capture', type=Path)
    ap.add_argument('--artifacts', type=Path)
    ap.add_argument('--real', action='store_true')
    args = ap.parse_args()
    cases = list(real_cases(True)) if args.real else list(crafted()) + list(real_cases())
    scripts = args.oracle.resolve() if args.oracle else PARSERS
    actual = {case[0]: run_case(case, scripts, bool(args.oracle), args.artifacts) for case in cases}
    if args.capture:
        args.capture.write_text(json.dumps(actual, sort_keys=True, indent=2) + '\n')
    else:
        expected = json.loads((HERE / 'expected/orca-c-bytes.json').read_text())
        for name, result in actual.items():
            assert result == expected[name], name + ': stdout/stderr/rc/files differ from original Perl'
        # The decoy replay must equal its clean sibling, not merely a golden.
        for name, result in actual.items():
            if name.endswith('-decoy'):
                assert result == actual[name[:-5] + 'clean'], name
        # Python 3.6 has no reconfigure(); retiring its wrapper must leave
        # the shared byte buffer open for the replacement text wrapper.
        legacy = '''import io, runpy, sys
class LegacyStream(io.TextIOWrapper):
    def __getattribute__(self, name):
        if name == "reconfigure":
            raise AttributeError(name)
        return super().__getattribute__(name)
sys.stdin = LegacyStream(sys.stdin.detach())
sys.stdout = LegacyStream(sys.stdout.detach())
runpy.run_path(sys.argv[1], run_name="__main__")
'''
        case = next(c for c in cases if c[0] == 'orca.vibfreq-frequency-clean')
        env = dict(os.environ, PYTHONPATH=str(PARSERS))
        proc = subprocess.run([sys.executable, '-c', legacy, str(PARSERS / case[1])],
                              input=case[2], stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, env=env)
        want = expected[case[0]]
        assert (proc.stdout.hex(), proc.stderr.hex(), proc.returncode) == (
            want['stdout'], want['stderr'], want['rc']), 'Python 3.6 stream fallback'
        print('PASS: Python 3.6 stream fallback matches original Perl golden')
    print('{}: {} cases; stdout, stderr, rc and every written file'.format(
        'CAPTURED' if args.capture else 'PASS', len(actual)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
