#!/usr/bin/env python3
"""Byte contracts captured from the original counterpoise/checks Perl scripts."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from ai_inputs_test import encoded

REPO = Path(__file__).resolve().parents[2]
GOLDEN = Path(__file__).with_name('expected') / 'cpparse-bytes.json'
SINGLE = (b'begin counterpoise\ncomplex -152.65\nfragment-1 -76.325\n'
          b'fragment-2 -76.324\nfragment-1-own -76.324\nfragment-2-own -76.3235\nend counterpoise\n')
SCAN = SINGLE.replace(b'complex -', b'points 2\ncomplex -', 1).replace(
    b'end counterpoise\n', b'') + b''.join(
        b'point-2-' + line + b'\n' for line in SINGLE.split(b'\n')[1:-2]) + b'end counterpoise\n'


def cases():
    seeds = {
        'single': SINGLE, 'scan': SCAN,
        'ghost-only': b'\n'.join(l for l in SINGLE.split(b'\n') if b'-own' not in l),
        'header-suffix': SINGLE.replace(b'begin counterpoise', b'begin counterpoise extra'),
        'wrong-header': b'x' + SINGLE, 'empty': b'', 'stray': b'\xff',
        'zero-points': SCAN.replace(b'points 2', b'points 0'),
        'bad-count': SCAN.replace(b'points 2', b'points 3'),
        'missing-point': SCAN.replace(b'point-2-', b'point-3-'),
        'missing-complex': SCAN.replace(b'point-2-complex', b'ignored'),
        'duplicate': SCAN + b'point-2-fragment-1 -1\n',
        'signature': SCAN.replace(b'point-2-fragment-2', b'point-2-fragment-3'),
        'missing-own': SCAN.replace(b'point-2-fragment-2-own', b'ignored'),
        'first-wrong-own': SCAN.replace(b'fragment-2-own', b'fragment-3-own'),
        'wrong-own': SCAN.replace(b'point-2-fragment-2-own', b'point-2-fragment-3-own'),
        'few-ghosts': SCAN.replace(b'fragment-2', b'ignored'),
        'no-complex': SINGLE.replace(b'complex -', b'ignored -'),
        'one-ghost': SINGLE.replace(b'fragment-2 -', b'ignored -'),
        'end-stops': SINGLE + b'complex 300\nfragment-3 100\n',
        'scan-past-end': SCAN + b'point-2-fragment-3 0\n',
        'duplicate-complex': SINGLE.replace(b'complex -152.65', b'complex 0\ncomplex -152.65'),
        'duplicate-count': SCAN.replace(b'points 2', b'points 2\npoints 0'),
        'fortran': SINGLE.replace(b'-76.325', b'-7.6325D+1'),
        'integer': SINGLE.replace(b'-76.325', b'-76'),
        'signed-zero': SINGLE.replace(b'-152.65', b'-0').replace(b'-76.325', b'0').replace(b'-76.324', b'0'),
    }
    for name, seed in sorted(seeds.items()):
        yield 'cp/' + name, 'scripts/parsers/counterpoise.parse', seed, None
    for name, seed in (('single', SINGLE), ('scan', SCAN)):
        for variant, data in [('truncated', seed[:-35]), ('no-lf', seed.rstrip(b'\n')),
                              ('crlf', seed.replace(b'\n', b'\r\n'))]:
            yield 'cp/' + name + '/' + variant, 'scripts/parsers/counterpoise.parse', data, None
        # Each interpreted value and separator is challenged independently.
        for i, match in enumerate(re.finditer(rb'-\d+(?:\.\d+)?', seed)):
            for label, value in [('stray', b'\xff'), ('nbsp', b'\xc2\xa0' + match.group()),
                                 ('prefix', b'3x'), ('leading-dot', b'.5'),
                                 ('exponent', b'1e2'), ('overflow', b'1e999')]:
                yield ('cp/%s/value-%d/%s' % (name, i, label), 'scripts/parsers/counterpoise.parse',
                       seed[:match.start()] + value + seed[match.end():], None)
    # Search all tracked tests and examples, including extensionless outputs.
    paths = subprocess.check_output(['git', 'ls-files', '-z', '--', 'tests', 'data/client/examples'], cwd=str(REPO)).split(b'\0')
    real, searched = 0, 0
    for raw in paths:
        if not raw:
            continue
        path = REPO / os.fsdecode(raw)
        if not path.is_file():
            continue
        searched += 1
        for i, m in enumerate(re.finditer(rb'(?m)^begin counterpoise[^\n]*\n.*?(?:^end counterpoise[^\n]*(?:\n|$)|\Z)', path.read_bytes(), re.S)):
            real += 1
            yield 'real/' + os.fsdecode(raw) + '/%d' % i, 'scripts/parsers/counterpoise.parse', m.group(), None
    print('SEARCH: %d tracked files in tests/ and data/client/examples/: %d real counterpoise blocks' % (searched, real))
    for label, value in [('normal', b'89%'), ('warning-boundary', b'90'), ('warning', b'91%'),
                         ('kill-boundary', b'95%'), ('kill', b'96%'), ('empty', b''),
                         ('stray', b'\xff'), ('nbsp', b'\xc2\xa096'), ('prefix', b'3x'),
                         ('numeric-prefix', b'96x'), ('raw-byte', b'96\xff'), ('negative', b'-1'), ('infinity', b'Infjunk'), ('negative-infinity', b'-Inf'), ('nan', b'NaN'), ('decimal', b'95.5%')]:
        # The sixth field is deliberate: this preserves the legacy df indexing.
        df = b'Filesystem a b c d e\n/dev/test 1 2 3 4 ' + value + b'\n'
        yield 'checks/' + label, 'scripts/ecce_checks', b'', df
    for label, df in [('truncated', b'Filesystem\n/dev/test 1'), ('no-output', b''),
                       ('leading-space', b'Filesystem\n /dev/test 1 2 3 96% /tmp\n'),
                       ('linux-df', b'Filesystem 1K-blocks Used Available Use% Mounted on\n/dev/test 100 96 4 96% /tmp\n')]:
        yield 'checks/' + label, 'scripts/ecce_checks', b'\xff\n', df


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--capture-perl', type=Path)
    parser.add_argument('--golden', type=Path, default=GOLDEN)
    parser.add_argument('--artifacts', type=Path)
    parser.add_argument('--only', choices=('cp', 'checks'))
    args = parser.parse_args()
    results = {}
    with tempfile.TemporaryDirectory(prefix='cpparse-') as tmp:
        root = args.artifacts or Path(tmp)
        for case, script, stdin, df in cases():
            if args.only and not case.startswith(args.only + '/') and not (args.only == 'cp' and case.startswith('real/')):
                continue
            work = root / case
            work.mkdir(parents=True)
            assert not any(work.iterdir()), 'fresh directories required'
            env = dict(os.environ, LC_ALL='C', PYTHONDONTWRITEBYTECODE='1')
            if df is not None:
                bindir = work / 'bin'
                bindir.mkdir()
                for name, output in [('hostname', b'test.example\n'), ('uname', b'Linux\n'), ('df', df)]:
                    # Fixtures are shell quoted as octal to preserve arbitrary bytes.
                    executable = bindir / name
                    executable.write_bytes(b"#!/bin/sh\nprintf '" + b''.join(('\\%03o' % b).encode() for b in output) + b"'\n")
                    executable.chmod(0o755)
                env['PATH'] = str(bindir.resolve()) + os.pathsep + env['PATH']
            target = args.capture_perl / Path(script).name if args.capture_perl else REPO / script
            command = ['perl', str(target.resolve())] if args.capture_perl else [sys.executable, str(target)]
            run = subprocess.run(command, input=stdin, stdout=subprocess.PIPE, stderr=subprocess.PIPE, cwd=str(work), env=env)
            observed = {'stdin': stdin, 'stdout': run.stdout, 'stderr': run.stderr, 'rc': ('%d\n' % run.returncode).encode()}
            observed.update({'file/' + str(p.relative_to(work)): p.read_bytes() for p in work.rglob('*') if p.is_file()})
            results[case] = {k: encoded(v) for k, v in observed.items()}
            for key, value in observed.items():
                dest = work / 'observed' / key
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(value)
        assert results, 'empty run'
        if args.capture_perl:
            args.golden.write_text(json.dumps(results, sort_keys=True, indent=2) + '\n')
        else:
            expected = json.loads(args.golden.read_text())
            if args.only:
                expected = {k: v for k, v in expected.items() if k.startswith(args.only + '/') or (args.only == 'cp' and k.startswith('real/'))}
            assert results == expected, 'byte mismatch: ' + ', '.join(k for k in set(results) | set(expected) if results.get(k) != expected.get(k))
    print(('CAPTURED' if args.capture_perl else 'PASS') + ': %d cases; stdout, stderr, rc and every file' % len(results))


if __name__ == '__main__':
    main()
