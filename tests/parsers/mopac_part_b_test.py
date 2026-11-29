#!/usr/bin/env python3
"""Perl-anchored MOPAC part B records, including bytes and malformed numbers."""
import argparse
import base64
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from eccejobmonitor_sim import read_desc, replay

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SCRIPTS = REPO / 'scripts/parsers'
NAMES = ('mo', 'mgf', 'vib', 'vibir', 'thermo', 'launchpp')
TOKENS = [('nbsp', b'\xc2\xa0'), ('digit', b'\xd9\xa3'),
          ('word', b'\xc3\x85'), ('overflow', b'*****'),
          ('prefix', b'3x'), ('empty', b''), ('stray', b'\xff')]
GOLDEN = HERE / 'expected/mopac-part-b.json'


def encode(data):
    return base64.b64encode(data).decode('ascii')


def snapshot(work):
    return {p.relative_to(work).as_posix(): encode(p.read_bytes())
            for p in sorted(work.rglob('*')) if p.is_file()}


def invoke(name, data, work, oracle=None, argv=None):
    path = (oracle if oracle else SCRIPTS) / ('mopac.' + name)
    cmd = ['perl' if oracle else sys.executable, str(path)]
    cmd += argv if argv is not None else ['.', 'GeoVib', 'SE', 'PM7', '0']
    p = subprocess.run(cmd, input=data, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, cwd=str(work), timeout=60)
    return dict(stdout=encode(p.stdout), stderr=encode(p.stderr), rc=p.returncode,
                files=snapshot(work))


def sites():
    mo = b'EIGENVECTORS\n Root No. 1\n 1 A1\n -2.000\n S H 1 0.5000\n'
    mgf = (b'1 MOPAC\n1 0 0 0\n1.200 0.000 0.000\n ORBITAL 2 1a1 -2.000\n'
           b' 0.500D+00\n INVERSE_MATRIX[1x1]=\n 1.000D+00\n Keywords:\n')
    vib = b' Root No. 1\n 1 A1\n 100.0\n 1 0.100\n 2 -0.200\n 3 0.300\n'
    ir = b' VIBRATION 1\n TRANSITION DIPOLE 1.200\n'
    thermo = b' 298.15 VIB.\n TOT. -57.000 2000.000 8.000 45.000\n'
    # Each row names a regex or numeric field, with one replaceable token.
    definitions = [
        ('mo', 'beta-header', mo, b'EIGENVECTORS', b'BETA @ EIGENVECTORS'),
        ('mo', 'eigen-header', mo, b'EIGENVECTORS', b'@EIGENVECTORS'),
        ('mo', 'root-leading', mo, b' Root', b'@Root'),
        ('mo', 'root-index', mo, b'No. 1', b'No. @'),
        ('mo', 'blank', mo, b' 1 A1', b'@\n 1 A1'),
        ('mo', 'sym-leading', mo, b' 1 A1', b'@1 A1'),
        ('mo', 'eigen-number', mo, b'-2.000', b'@'),
        ('mo', 'coefficient-leading', mo, b' S H', b'@S H'),
        ('mo', 'coefficient-index', mo, b'H 1 ', b'H @ '),
        ('mo', 'coefficient-value', mo, b'0.5000', b'@'),
        ('mo', 'sym-token', mo, b'A1', b'@'),
        ('mgf', 'atom-count', mgf, b'1 MOPAC', b'@ MOPAC'),
        ('mgf', 'atomic-number', mgf, b'\n1 0 0 0', b'\n@ 0 0 0'),
        ('mgf', 'zeta-s', mgf, b'1.200', b'@'),
        ('mgf', 'zeta-p', mgf, b'0.000 0.000', b'@ 0.000'),
        ('mgf', 'zeta-d', mgf, b'0.000 0.000', b'0.000 @'),
        ('mgf', 'orbital-leading', mgf, b' ORBITAL', b'@ORBITAL'),
        ('mgf', 'occupation', mgf, b'ORBITAL 2', b'ORBITAL @'),
        ('mgf', 'sym-index', mgf, b'1a1', b'@1a1'),
        ('mgf', 'energy', mgf, b'-2.000', b'@'),
        ('mgf', 'coefficient-whitelist', mgf, b' 0.500D+00', b'@0.500D+00'),
        ('mgf', 'coefficient-exponent', mgf, b'0.500D+00', b'0.500D+@'),
        ('mgf', 'coefficient-mantissa', mgf, b'0.500D+00', b'@.500D+00'),
        ('mgf', 'inverse-rows', mgf, b'[1x1]', b'[@x1]'),
        ('mgf', 'inverse-columns', mgf, b'[1x1]', b'[1x@]'),
        ('mgf', 'inverse-number', mgf, b'1.000D+00', b'@.000D+00'),
        ('mgf', 'keywords', mgf, b' Keywords:', b'@Keywords:'),
        ('vib', 'root-leading', vib, b' Root', b'@Root'),
        ('vib', 'root-index', vib, b'No. 1', b'No. @'),
        ('vib', 'blank', vib, b' 1 A1', b'@\n 1 A1'),
        ('vib', 'frequency', vib, b'100.0', b'@'),
        ('vib', 'sym-token', vib, b'A1', b'@'),
        ('vib', 'displacement-leading', vib, b' 1 0.100', b'@1 0.100'),
        ('vib', 'displacement-index', vib, b' 1 0.100', b' @ 0.100'),
        ('vib', 'displacement-number', vib, b'0.100', b'@'),
        ('vibir', 'stanza-leading', ir, b' VIBRATION', b'@VIBRATION'),
        ('vibir', 'stanza-index', ir, b'VIBRATION 1', b'VIBRATION @'),
        ('vibir', 'dipole-leading', ir, b' TRANSITION', b'@TRANSITION'),
        ('vibir', 'dipole-number', ir, b'1.200', b'@'),
        ('thermo', 'temperature-leading', thermo, b' 298.15', b'@298.15'),
        ('thermo', 'temperature-number', thermo, b'298.15', b'@'),
        ('thermo', 'total-leading', thermo, b' TOT.', b'@TOT.'),
    ]
    for label, field in [('hof', b'-57.000'), ('thermal-h', b'2000.000'),
                         ('heatcap', b'8.000'), ('entropy', b'45.000')]:
        definitions.append(('thermo', label, thermo, field, b'@'))
    for name, label, clean, old, template in definitions:
        for token_label, token in TOKENS:
            data = clean.replace(old, template.replace(b'@', token), 1)
            yield name+'-'+label+'-'+token_label, name, data, {'mopacInputGeom': b'H 0 0 0\n'} if name == 'vib' else {}, None
    # Geometry-side-file conversions happen after the regex recognises modes.
    for side in ('mopacInputGeom', 'mopacForceGeom'):
        for c in range(1,4):
            for token_label, token in TOKENS:
                row = [b'H', b'0', b'0', b'0']
                row[c] = token
                files = {s: b'H 0 0 0\n' for s in ('mopacInputGeom','mopacForceGeom')}
                files[side] = b' '.join(row)+b'\n'
                yield 'vib-'+side+'-coord'+str(c)+'-'+token_label, 'vib', vib, files, None
    for label, name, clean, old, new in (
            ('mo-energy', 'mo', mo, b'-2.000', b'-0.000'),
            ('mgf-energy', 'mgf', mgf, b'-2.000', b'-0.000'),
            ('mgf-coefficient', 'mgf', mgf, b'0.500D+00', b'-0.00000000D+00'),
            ('mgf-inverse', 'mgf', mgf, b'1.000D+00', b'-0.00000000D+00'),
            ('mgf-coefficient-no-inverse', 'mgf', mgf.replace(b'INVERSE_MATRIX', b'IGNORED'), b'0.500D+00', b'-0.00000000D+00'),
            ('thermo-hof', 'thermo', thermo, b'-57.000', b'-0.000'),
            ('thermo-entropy', 'thermo', thermo, b'45.000', b'-0.000'),
            ('vib-displacement', 'vib', vib, b'0.100', b'-0.000')):
        yield 'signed-zero-'+label, name, clean.replace(old, new), {'mopacInputGeom': b'H 0 0 0\n'} if name == 'vib' else {}, None
    yield 'signed-zero-thermo-zero-temperature', 'thermo', thermo.replace(b'298.15', b'0.00').replace(b'-57.000', b'-0.000'), {}, None
    deck = (HERE / 'fixtures/mopac/ch4_geovib.mop').read_bytes()
    for label, token in TOKENS:
        for site in ('numProcs', 'hamiltonian-leading', 'hamiltonian-boundary', 'threads-digit', 'threads-space', 'param-leading', 'comment', 'colon'):
            params = b'inputFile: deck.mop\nnumProcs: 3\n'
            data = deck
            if site == 'numProcs':
                params = params.replace(b'3', token)
            elif site == 'param-leading':
                params = params.replace(b'numProcs:', token+b'numProcs:')
            elif site == 'comment':
                params += b'numProcs: 3 '+token+b'! comment\n'
            elif site == 'colon':
                params += token+b': unused\n'
            elif site == 'hamiltonian-leading':
                data = token+data
            elif site == 'hamiltonian-boundary':
                data = data.replace(b'PM7', b'PM7'+token)
            elif site == 'threads-digit':
                data = data.replace(b'PM7', b'PM7 THREADS='+token)
            else:
                data = data.replace(b'PM7', b'PM7 THREADS'+token+b'=2')
            yield 'launch-'+site+'-'+label, 'launchpp', b'', {'deck.mop': data, 'postParams': params}, ['-p', 'postParams']
    for label, argv in [('version',['-v']), ('attached',['-ppostParams']),
                        ('unknown',['-z','-p','postParams']), ('stop',['--','-v']),
                        ('merged',['-vp','postParams'])]:
        files = {'deck.mop': deck, 'postParams': b'inputFile: deck.mop\nnumProcs: 3\n'}
        yield 'launch-option-'+label, 'launchpp', b'', files, argv
    yield 'launch-geovib-idempotence', 'launchpp', b'', {
        'deck.mop': deck.replace(b'PM7', b'PM7 THREADS=2 THREADS = 4'),
        'postParams': b'inputFile: deck.mop\nnumProcs: 3\n'}, ['-p','postParams']


def records(oracle=None):
    with tempfile.TemporaryDirectory(prefix='ecce-mopac-b-') as temp:
        root = Path(temp)
        for label, name, data, files, argv in sites():
            work = root / label
            work.mkdir()
            for path, contents in files.items():
                (work / path).write_bytes(contents)
            yield label, invoke(name, data, work, oracle, argv)
        desc = read_desc(str(SCRIPTS/'mopac.desc'))
        fixtures = sorted((HERE/'fixtures/mopac').glob('*.out'))
        fixtures += [REPO/'data/client/examples/getting-started/mopac-ammonia/ammonia.out']
        for fixture in fixtures:
            work = root / ('real-'+fixture.stem)
            work.mkdir()
            result = replay(desc, str(fixture))
            assert result.runaway is None, str(fixture)
            for entry in desc.live_entries():
                for i, block in enumerate(result.delivered_for(entry)):
                    data = block.text.encode('utf-8').replace(b'\xef\xbf\xbd', b'\xff')
                    name = entry.script.split('.',1)[1]
                    if name in NAMES:
                        record = invoke(name, data, work, oracle)
                        yield fixture.stem+'-'+entry.script+'-'+str(i), record
                    else:
                        script = SCRIPTS/entry.script
                        interpreter = sys.executable if b'python' in script.read_bytes().split(b'\n',1)[0] else 'perl'
                        p = subprocess.run([interpreter,str(script),'.','GeoVib','SE','PM7','0'],
                                           input=data, cwd=str(work), stdout=subprocess.PIPE,
                                           stderr=subprocess.PIPE, timeout=60)
                        assert p.returncode == 0, (entry.script, p.stderr)
            mgf = fixture.with_suffix('.mgf')
            if mgf.exists():
                yield fixture.stem+'-mopac.mgf', invoke('mgf', mgf.read_bytes(), work, oracle)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--oracle', type=Path)
    parser.add_argument('--capture', type=Path)
    parser.add_argument('--artifacts', type=Path)
    args = parser.parse_args()
    actual = dict(records(args.oracle))
    for label, value in actual.items():
        if label.startswith('ch4_force_bytes-'):
            assert value == actual[label.replace('ch4_force_bytes-', 'ch4_force-', 1)], label+' differs from clean sibling'
    if args.capture:
        args.capture.write_text(json.dumps(actual, sort_keys=True, indent=2)+'\n', encoding='utf-8')
    if args.artifacts:
        for label, record in sorted(actual.items()):
            folder = args.artifacts/label
            folder.mkdir(parents=True, exist_ok=True)
            for key in ('stdout','stderr'):
                (folder/key).write_bytes(base64.b64decode(record[key]))
            (folder/'rc').write_text(str(record['rc'])+'\n')
            for path, value in record['files'].items():
                target = folder/'files'/path
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(base64.b64decode(value))
    if not args.capture:
        expected = json.loads(GOLDEN.read_text(encoding='utf-8'))
        assert actual.keys() == expected.keys(), 'case set differs'
        for label in sorted(actual):
            assert actual[label] == expected[label], label+' differs from original Perl'
            print('PASS '+label+': stdout/stderr/rc/files')
    else:
        print('Captured {} records from {}'.format(len(actual), args.oracle or 'Python'))
    return 0


if __name__ == '__main__':
    sys.exit(main())
