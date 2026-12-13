#!/usr/bin/env python3
"""Compare Gaussian's basis translator to original-Perl byte goldens.

--capture TREE captures TREE's original Perl translator and modules.
--artifacts DIR retains the input, both streams, rc and written files.
"""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SCRIPTS = REPO / 'scripts/parsers'
FIXTURES = HERE / 'fixtures/gaussian-expt-basis'
GOLDEN = HERE / 'expected/gaussian-expt-basis-bytes.json'
TOKENS = (b'\xc2\xa0', b'\xd9\xa3', b'\xc3\x85', b'*****', b'3x', b'', b'\xff')
ARGS = ('fragment.frag', 'basis.echo', 'import')


def inputs():
    frag = (FIXTURES / 'clean.frag').read_bytes()
    clean = (FIXTURES / 'clean.echo').read_bytes()
    yield 'real-hcl-gfinput', ARGS, (FIXTURES / 'hcl.frag').read_bytes(), (FIXTURES / 'hcl.echo').read_bytes()
    yield 'clean', ARGS, frag, clean
    yield 'decoy', ARGS, frag, (FIXTURES / 'decoy.echo').read_bytes()
    for i, token in enumerate(TOKENS):
        # Every regex/split/numeric site in rdGaussianGBS, including the
        # unanchored shell regex and the greedy primitive capture fields.
        for site, old, new in (
                ('coord-keyword', b'cards:', b'cards' + token + b':'),
                ('coord-space', b'cards: (', b'cards:' + token + b'('),
                ('coord-value', b'5D, 7F', token),
                ('coord-trailing', b'7F)', b'7F)' + token),
                ('centers-leading', b' Centers:', token + b'Centers:'),
                ('centers-value', b'1 2\n', token + b' 2\n'),
                ('centers-split', b'1 2\n', b'1' + token + b'2\n'),
                ('shell-leading', b' S 1', token + b'S 1'),
                ('shell-word', b' S 1', b' ' + token + b' 1'),
                ('shell-count', b'S 1 1.00', b'S ' + token + b' 1.00'),
                ('shell-split', b'S 1 1.00', b'S' + token + b'1 1.00'),
                ('shell-scale-space', b'1 1.00', b'1' + token + b'1.00'),
                ('shell-scale', b'1.00\n', token + b'\n'),
                ('shell-trailing', b'1.00\n', b'1.00' + token + b'\n'),
                ('primitive-leading', b' Exponent=', token + b'Exponent='),
                ('primitive-exp-space', b'Exponent= ', b'Exponent=' + token),
                ('primitive-exp', b'1.25D+00', token),
                ('primitive-separator', b' Coefficients=', token + b'Coefficients='),
                ('primitive-coeff-space', b'Coefficients= ', b'Coefficients=' + token),
                ('primitive-coeff', b'.5\n', token + b'\n'),
                ('primitive-coeff-split', b'.5\n', b'.5' + token + b'.25\n'),
                ('primitive-coeff-trailing', b'.5\n', b'.5' + token + b'\n'),
                ('comment', b'1.00\n', b'1.00 #' + token + b'\n'),
                ('terminator', b'****', b'***' + token + b'*')):
            assert old in clean, site
            yield '{}-{}'.format(site, i), ARGS, frag, clean.replace(old, new)
        for site, old, new in (
                ('mvm-header', b'atom_list:', token + b'atom_list:'),
                ('mvm-symbol', b'C 0', token + b' 0'),
                ('mvm-leading', b'C 0', token + b'C 0'),
                ('mvm-trailing', b'H 0 0 1\n', b'H 0 0 1' + token + b'\n'),
                ('mvm-split', b'C 0', b'C' + token + b'0')):
            yield '{}-{}'.format(site, i), ARGS, frag.replace(old, new), clean
    for coords in (b'6D', b'10F', b'15G', b'21H', b'28I', b'5D', b'7F', b'9G', b'11H', b'13I', b'5D 6D', b''):
        yield 'coords-' + coords.decode().replace(' ', '-'), ARGS, frag, clean.replace(b'5D, 7F', coords)
    for center in (b'0', b'-1', b'3', b'100', b'1.9', b'.9', b'-.9', b'-1.9', b'1e0', b'1e999', b'-1e999', b'1D0', b'1 1 2'):
        yield 'center-' + center.decode().replace(' ', '-'), ARGS, frag, clean.replace(b'1 2\n', center + b'\n')
    for name, body in (
            ('wrapped-centers', clean.replace(b'Centers: 1 2', b'Centers: 1\n Centers: 2')),
            ('duplicate-groups', clean + clean.replace(b'1.25D+00', b'2D+00')),
            ('two-shells', clean.replace(b' ****', b' SP 1 1.00\n Exponent= 2D+00 Coefficients= .2D+00 .3D+00\n ****')),
            ('failed-first-row', clean.replace(b' Exponent= 1.25D+00 Coefficients= .5', b'broken')),
            ('failed-second-row', clean.replace(b'S 1 1.00', b'S 2 1.00').replace(b' ****', b'broken\n ****')),
            ('eof-rows', clean.replace(b'S 1 1.00', b'S 3 1.00').split(b' ****')[0]),
            ('no-terminator', clean.split(b' ****')[0]),
            ('no-newline', clean.rstrip(b'\n')),
            ('empty', b''),
            ('no-centers', clean.replace(b' Centers: 1 2\n', b''))):
        yield name, ARGS, frag, body
    yield 'mvm-no-newline', ARGS, b'atom_list:\nC', clean
    yield 'mvm-blank-row', ARGS, frag + b'\n', clean
    yield 'mvm-empty', ARGS, b'', clean
    for name, args in (
            ('plain', ARGS[:2]), ('help', ('-h',)), ('version', ('-v',)),
            ('merged-options', ('-vh',)), ('unknown-option', ('-z',) + ARGS),
            ('long-help', ('--help',) + ARGS), ('long-version', ('--version',) + ARGS),
            ('double-dash', ('--',) + ARGS), ('bad-mode', ARGS[:2] + ('bad',)),
            ('extra-args', ARGS + ('extra',)), ('no-args', ()),
            ('missing-basis', ('fragment.frag', 'missing')),
            ('missing-fragment', ('missing', 'basis.echo'))):
        yield 'cli-' + name, args, frag, clean


def writer_inputs():
    row = [['SP', [['1.25D+00', '.5', '.25']]]]
    ecp = {'C': ['2', [['ul', [{'Rexponent': '2', 'GaussExponent': '1.25',
                               'Coefficient': '-.5'}]]]], 'polarization': 'spherical'}
    yield 'all-numeric', dict(gbs={'coordinants': 'cartesian', 'C': row},
                              dftXCfitting={'coordinants': 'spherical', 'H': row},
                              dftCDfitting={'coordinants': '', 'C': row}, ecp=ecp)
    yield 'all-named', dict(name_gbs={'coordinants': 'spherical', 'H': '"sto-3g"'},
                            name_dftXCfitting={'coordinants': '', 'H': '"xc"'},
                            name_dftCDfitting={'coordinants': '', 'C': '"cd"'},
                            name_ecp={'C': '"ecp"'})
    yield 'empty', {}
    yield 'empty-sections', dict(gbs={'coordinants': 'spherical'}, ecp={})
    for i, token in enumerate(TOKENS + (b'0', b'1.25D+00', b'1e999')):
        value = token.decode('latin1')
        for field in ('Rexponent', 'GaussExponent', 'Coefficient'):
            primitive = dict(Rexponent='2', GaussExponent='1.25', Coefficient='-.5')
            primitive[field] = value
            yield 'ecp-{}-{}'.format(field, i), {'ecp': {'C': ['2', [['S', [primitive]]]]}}
        for name in ('"aug-cc-pwCVTZ"', '"aug-cc-pV5Z"', '"d-aug-cc-pVQZ"', '"cc-pcv5z"', '"sto-3g"'):
            yield 'name-{}-{}'.format(name.strip('"'), i), {
                'name_gbs': {'C': value + name, 'coordinants': 'cartesian'},
                'gbs': {'C': row, 'coordinants': 'spherical'}}
    for name in ('"aug-pV7Z"', '"aug-mcc-pV8Z"', '"d-aug-cc-pV(5+d)Z"', '"AUG-CC-PWCVTZ"'):
        yield 'blocklist-' + name.strip('"'), {
            'name_gbs': {'C': name}, 'gbs': {'C': row}}


def perl_literal(value):
    if isinstance(value, dict):
        return '{' + ','.join(perl_literal(k) + '=>' + perl_literal(v)
                              for k, v in sorted(value.items())) + '}'
    if isinstance(value, list):
        return '[' + ','.join(perl_literal(v) for v in value) + ']'
    return 'pack("H*","' + value.encode('latin1').hex() + '")'


def run_writer(tree, basis, capture, binary):
    with tempfile.TemporaryDirectory(prefix='.gaussian-expt-test-', dir=str(REPO)) as tmp:
        if capture:
            # pack constructs the same byte strings that the original file
            # readers passed to this module; no Unicode-aware Perl JSON layer.
            script = 'require "wrNWChemGBS.pm"; wrNWChem(' + perl_literal(basis) + ');'
            command = ['perl', '-I' + str(tree / 'scripts/parsers'), '-e', script]
        else:
            script = ("import json, sys; from wrNWChemGBS import wrNWChem; "
                      "sys.stdout.reconfigure(encoding='latin1'); "
                      "convert=lambda x: {k:convert(v) for k,v in x.items()} if isinstance(x,dict) "
                      "else [convert(v) for v in x] if isinstance(x,list) else x.encode('latin1'); "
                      "bs=json.load(sys.stdin); wrNWChem(convert(bs) if " + str(binary) + " else bs, " + str(binary) + ")")
            command = [sys.executable, '-c', script]
        p = subprocess.run(command, input=json.dumps(basis).encode('ascii'), cwd=tmp,
                           env=dict(os.environ, PYTHONPATH=str(tree / 'scripts/parsers'),
                                    PYTHONDONTWRITEBYTECODE='1'), stdout=subprocess.PIPE,
                           stderr=subprocess.PIPE, timeout=15)
        files = {str(f.relative_to(tmp)): f.read_bytes().hex()
                 for f in Path(tmp).rglob('*') if f.is_file()}
        return dict(stdout=p.stdout.hex(), stderr=p.stderr.hex(), rc=p.returncode, files=files)


def run(tree, interpreter, args, frag, data):
    with tempfile.TemporaryDirectory(prefix='.gaussian-expt-test-', dir=str(REPO)) as tmp:
        work = Path(tmp)
        # A fixed relative module path keeps Perl diagnostics byte-exact and
        # relocatable, without normalising stdout, stderr or field contents.
        modules = work / 'oracle/scripts/parsers'
        modules.mkdir(parents=True)
        if interpreter == 'perl':
            for name in ('rdGaussianGBS.pm', 'wrNWChemGBS.pm'):
                shutil.copyfile(str(tree / 'scripts/parsers' / name), str(modules / name))
        shutil.copyfile(str(tree / 'scripts/parsers/gaussian-942std'), str(work / 'gaussian-942std'))
        (work / 'fragment.frag').write_bytes(frag)
        (work / 'basis.echo').write_bytes(data)
        initial = {p.relative_to(work) for p in work.rglob('*') if p.is_file()}
        p = subprocess.run([interpreter, 'gaussian-942std'] + list(args), input=b'',
                           cwd=tmp, env=dict(os.environ, ECCE_HOME='oracle',
                                             PYTHONPATH=str(tree / 'scripts/parsers'),
                                             PYTHONDONTWRITEBYTECODE='1'),
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=15)
        files = {str(p.relative_to(work)): p.read_bytes().hex()
                 for p in sorted(work.rglob('*')) if p.is_file() and p.relative_to(work) not in initial}
        return dict(stdout=p.stdout.hex(), stderr=p.stderr.hex(), rc=p.returncode, files=files)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--capture', type=Path)
    ap.add_argument('--golden', type=Path, default=GOLDEN)
    ap.add_argument('--artifacts', type=Path)
    args = ap.parse_args()
    results = {}
    for name, argv, frag, data in inputs():
        assert name not in results, name
        result = run(args.capture or REPO, 'perl' if args.capture else sys.executable,
                     argv, frag, data)
        results[name] = result
        if args.artifacts:
            dest = args.artifacts / name
            dest.mkdir(parents=True, exist_ok=True)
            (dest / 'input.frag').write_bytes(frag)
            (dest / 'input.echo').write_bytes(data)
            (dest / 'argv.json').write_text(json.dumps(argv) + '\n')
            for key in ('stdout', 'stderr'):
                (dest / key).write_bytes(bytes.fromhex(result[key]))
            (dest / 'rc').write_text(str(result['rc']) + '\n')
            (dest / 'files.json').write_text(json.dumps(result['files'], sort_keys=True) + '\n')
            for filename, body in result['files'].items():
                path = dest / 'written' / filename
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(bytes.fromhex(body))
    for name, basis in writer_inputs():
        for binary in (False, True):
            key = 'writer-{}-{}'.format('bytes' if binary else 'text', name)
            result = run_writer(args.capture or REPO, basis, bool(args.capture), binary)
            results[key] = result
            if args.artifacts:
                dest = args.artifacts / key
                dest.mkdir(parents=True, exist_ok=True)
                (dest / 'input.json').write_text(json.dumps(basis) + '\n')
                for field in ('stdout', 'stderr'):
                    (dest / field).write_bytes(bytes.fromhex(result[field]))
                (dest / 'rc').write_text(str(result['rc']) + '\n')
                (dest / 'files.json').write_text(json.dumps(result['files'], sort_keys=True) + '\n')
    # The decoy fixture's expected values are the clean Perl sibling's values.
    assert results['clean'] == results['decoy'], 'decoy changed clean values'
    assert bytes.fromhex(results['real-hcl-gfinput']['stdout']) == (FIXTURES / 'hcl.perl.gbs').read_bytes()
    assert len(results) >= 240, 'empty or truncated input generator'
    if args.capture:
        args.golden.write_text(json.dumps(results, indent=2, sort_keys=True) + '\n')
        print('CAPTURE: {} original-Perl cases'.format(len(results)))
    else:
        expected = json.loads(args.golden.read_text())
        assert results.keys() == expected.keys(), 'case inventory differs'
        failures = [name for name in results if results[name] != expected[name]]
        for name in failures:
            print('FAIL: ' + name)
            for key in results[name]:
                if results[name][key] != expected[name][key]:
                    print('  {}: expected {!r}, got {!r}'.format(key, expected[name][key], results[name][key]))
        if failures:
            return 1
        print('PASS: {} cases; stdout, stderr, rc and every written file byte-identical to original Perl'.format(len(results)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
