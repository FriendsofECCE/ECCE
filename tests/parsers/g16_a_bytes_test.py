#!/usr/bin/env python3
"""Gaussian property byte contracts, captured from the original Perl.

--capture TREE writes the golden with Perl from TREE/scripts/parsers.
--artifacts DIR retains framed streams and every side-file snapshot for cmp.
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

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SCRIPTS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')
NAMES = ('routeflag null solv egrad codebasis counterpoise solvmodel ke symmetry '
         'mulliken fermicon rmsdp deltae irc cpusec octapole scan dipole quadpole '
         'thermo egradvec hexpole ircgeom esp').split()
GOLDEN = HERE / 'expected/g16-a-bytes.json'
FIXTURES = [
    ('h2o_optfreq.log', 'GeoVib'), ('h2o_optfreq_a_bytes.log', 'GeoVib'),
    ('h2o_smd.log', 'GeoVib'), ('octane_pcm.log', 'Geometry'),
    ('hcl_ccpvtz_gfinput.log', 'Energy'), ('oh_uhf.log', 'Energy'),
    ('hcn_irc.log', 'IRC'), ('h2o2_dihedral_scan.log', 'Geometry'),
    ('h2co_tddft.log', 'Geometry'), ('h2o_freq_thermo.log', 'GeoVib'),
]
MUTATIONS = [b'\xc2\xa0', b'\xd9\xa3', b'\xc3\x85', b'*****', b'3x', b'', b'\xff']
SEEDS = {
    'routeflag': b' # Opt TD=(NStates=3)\n',
    'null': b' ignored\n',
    'solv': b' SMD-CDS (non-electrostatic) energy (kcal/mol) = 1.43\n',
    'egrad': b' Cartesian Forces: Max 1.234D-03 RMS 0.001\n',
    'codebasis': b' general basis input\n 1 0\n S 2 1.00\n 1.234D+02 0.50D-01\n 0.3 0.9\n ****\n',
    'counterpoise': b' Counterpoise corrected energy = -152.725227550534D+00\n BSSE energy = 0.005373000746\n sum of fragments = -152.719420923897\n complexation energy = -7.02 kcal/mole (raw)\n complexation energy = -3.64 kcal/mole (corrected)\n',
    'solvmodel': b' Model : PCM.\n Atomic radii : SMD-Coulomb.\n Solvent : Generic,\n Eps = 30.0\n Eps(infinity) = 2.0164\n',
    'ke': b' N-N= 1.25D+01 E-N= -3.0 KE= 2.5D+01\n',
    'symmetry': b' Full point group C2V NOp 4\n',
    'mulliken': b' 1 O -0.50\n 2 H 0.50\n Sum of Mulliken charges = 0.00\n',
    'fermicon': b' 1 O 0.1234\n 2 H -0.1234\n -------------------\n',
    'rmsdp': b' RMSDP= 3.97D-02 MaxDP=1.74D-01\n',
    'deltae': b' E=-0.533603067515587D+03 Delta-E= -1.125464774809\n',
    'irc': b' relative to the TS energy of -93.0\n RxCoord\n 1 -0.1 -0.2\n 2 0.0 0.0\n 3 -0.1 0.2\n',
    'cpusec': b' Job cpu time: 1 days 2 hours 3 minutes 4.5 seconds.\n\x01\n',
    'octapole': b' XXX= 1.0 YYY= 2.0 ZZZ= 3.0 XYY= 4.0\n XXY= 5.0 XXZ= 6.0 XZZ= 7.0 YZZ= 8.0\n YYZ= 9.0 XYZ= 10.0\n',
    'scan': b' add -100.0 to energies\n 1 2 3\n Eigenvalues -- -0.1 -0.2 -0.3\n R1 1.00 1.01 1.02\n D1 170.0 180.0 -170.0\n',
    'dipole': b' X= 1.0 Y= 2.0 Z= 3.0\n',
    'quadpole': b' XX= 1.0 YY= 2.0 ZZ= 3.0\n XY= 4.0 XZ= 5.0 YZ= 6.0\n',
    'thermo': b' Temperature 298.150 Kelvin. Pressure 1.00000 Atm.\n Rotational symmetry number 2\n Zero-point correction= 0.024386\n Sum of electronic and thermal Energies= -74.938683\n Sum of electronic and thermal Enthalpies= -74.937739\n Sum of electronic and thermal Free Energies= -74.959907\n E (Thermal) CV S\n Total 17.080 5.968 46.658\n',
    'egradvec': b' 1 8 0.000000000 -0.010383238 0.007189418\n -----\n',
    'hexpole': b' XXXX= 1.0 YYYY= 2.0 ZZZZ= 3.0 XXXY= 4.0\n XXXZ= 5.0 YYYX= 6.0 YYYZ= 7.0 ZZZX= 8.0\n ZZZY= 9.0 XXYY= 10.0 XXZZ= 11.0 YYZZ= 12.0\n XXYZ= 13.0 YYXZ= 14.0 ZZXY= 15.0\n',
    'ircgeom': b' CURRENT STRUCTURE\n 1 8 0.0 0.1 0.2\n 2 -1 0.3 0.4 0.5\n NET REACTION COORDINATE UP TO THIS POINT = 0.20000\n',
    'esp': b'Potential\nSCF Total Density\n 3 0 0 0\n 1 1 0 0\n 1 0 1 0\n 2 0 0 1\n 8 0 0 0 0\n 1 0 0 0 0\n 1 0 0 0 0\n 1.0 2.0\n',
}


def adversarial():
    for name in NAMES:
        seed = SEEDS[name]
        initial = {'g16IrcE': b'-93.123456\n', 'g16IrcDir': b'REVERSE\n'} if name == 'ircgeom' else {}
        rt = 'IRC' if name in ('irc', 'ircgeom') else 'GeoVib'
        yield name + '/clean', name, seed, rt, initial
        # Each token position and every line's leading whitespace is exercised
        # separately, so an early rejection cannot hide a later numeric site.
        for site, m in enumerate(re.finditer(rb'\S+', seed, re.ASCII)):
            for v, value in enumerate(MUTATIONS):
                data = seed[:m.start()] + value + seed[m.end():]
                yield '%s/token-%d-%d' % (name, site, v), name, data, rt, initial
        lines = seed.splitlines(keepends=True)
        for i, line in enumerate(lines):
            for v, value in enumerate(MUTATIONS):
                data = b''.join(lines[:i] + [value + line.lstrip(b' \t')] + lines[i + 1:])
                yield '%s/leading-%d-%d' % (name, i, v), name, data, rt, initial
        for label, data in [('empty', b''), ('cut', seed[:-1]), ('cr', seed.replace(b'\n', b'\r\n'))]:
            yield name + '/' + label, name, data, rt, initial
    extras = [
        ('solvmodel', b' Model : PCM.\n Solvent : Water, Eps= 78.355300\n', {}),
        ('solvmodel', b' Model : PCM.\n Solvent : Other, Eps= 30.0\n', {}),
        ('solvmodel', b' Model : PCM.\n Eps = 30.0\n', {}),
        ('dipole', b' Dipole moment= 1.0 2.0 3.0\n', {}),
        ('codebasis', b' 1 0\n SP 2 1.0\n 1.0 2.0\n', {}),
        ('scan', b' Eigenvalues -- -1.0 -2.0 -3.0\n R1 1.0 2.0 3.0\n', {}),
        ('scan', b' Eigenvalues -- -1.0 -2.0 -3.0\n R1 1.0 1.0001 1.0002\n', {}),
        ('ircgeom', b' Point Number 1 in FORWARD path direction\n', {}),
        ('ircgeom', b' Start new reaction path calculation\n', {'g16IrcInput': b'0.0 0.1 0.2\n', 'g16IrcE': b'-93.0\n', 'g16IrcPoints': b'old\n'}),
        ('ircgeom', b' Start new reaction path calculation\n', {'g16IrcInput': b'0.0 0.1 0.2\n', 'g16IrcPoints': b'old\n'}),
        ('ircgeom', SEEDS['ircgeom'], {'g16IrcE': b'-93.0\n'}),
        ('irc', SEEDS['irc'], {'g16IrcPoints': b'0.2 -93.1\n0.0 -93.0\n-0.2 -93.1\n'}),
        ('irc', SEEDS['irc'], {'g16IrcPoints': b'0.3 -93.1\n0.0 -93.0\n-0.2 -93.1\n'}),
        ('irc', SEEDS['irc'], {'g16IrcPoints': b'0.0 -93.0\n'}),
    ]
    for name, initial in [
            ('irc', {'g16IrcPoints': b'0.2 -93.1\n0.0 -93.0\n-0.2 -93.1\n'}),
            ('ircgeom', {'g16IrcE': b'-93.0\n', 'g16IrcDir': b'REVERSE\n',
                         'g16IrcPoints': b'0.0 -93.0\n'})]:
        for filename, body in initial.items():
            for site, match in enumerate(re.finditer(rb'\S+', body, re.ASCII)):
                for v, value in enumerate(MUTATIONS):
                    changed = dict(initial)
                    changed[filename] = body[:match.start()] + value + body[match.end():]
                    yield ('%s/file-%s-%d-%d' % (name, filename, site, v), name,
                           SEEDS[name], 'IRC', changed)
    yield 'irc/blank-point', 'irc', SEEDS['irc'], 'IRC', {'g16IrcPoints': b' \n0.0 -93.0\n-0.2 -93.1\n'}
    for i, (name, data, initial) in enumerate(extras):
        yield 'extra-%d' % i, name, data, 'IRC' if name.startswith('irc') else 'GeoVib', initial


def invoke(tree, name, data, rt, work):
    path = (SCRIPTS if tree == REPO else tree / 'scripts/parsers') / ('gaussian-16.' + name)
    interpreter = 'perl' if path.read_bytes().split(b'\n', 1)[0].endswith(b'perl') else sys.executable
    proc = subprocess.run([interpreter, str(path), '.', rt, 'SCF', 'RHF', '0'],
                          input=data, cwd=str(work), env=dict(os.environ, ECCE_HOME=str(tree),
                          PYTHONDONTWRITEBYTECODE='1'), stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, timeout=30)
    files = {p.name: p.read_bytes().hex() for p in sorted(work.iterdir()) if p.is_file()}
    return dict(stdout=proc.stdout.hex(), stderr=proc.stderr.hex(), rc=proc.returncode, files=files)


def cases(tree, selected=None):
    desc = read_desc(str(SCRIPTS / 'gaussian-16.desc'))
    sources = [('tests/parsers/fixtures/gaussian-16/' + f, rt) for f, rt in FIXTURES]
    sources += [('tests/data/g16_water_dimer_counterpoise.txt', 'Energy'),
                ('tests/jobstore/fixtures/N2-1/g16.g16out', 'Energy')]
    sources += [('data/client/examples/workflows/sn2-cl-ch3br/g16-%s/sn2_%s.out' % (x, x), rt)
                for x, rt in [('scan', 'Geometry'), ('irc', 'IRC'), ('reactant', 'Geometry')]]
    for source, rt in sources if selected is None else []:
        with tempfile.TemporaryDirectory(prefix='ecce-g16a-') as tmp:
            # latin1 is a reversible transport around the simulator's text API.
            path = Path(tmp) / 'input.log'
            path.write_text((REPO / source).read_bytes().decode('latin1'), encoding='utf-8')
            result = replay(desc, str(path))
            assert result.runaway is None, source
            work = Path(tmp) / 'work'
            work.mkdir()
            counts = {}
            for block in sorted((b for b in result.blocks if b.delivered), key=lambda b: b.begin_line):
                script = block.entry.script
                if not script:
                    continue
                name = script.replace('gaussian-16.', '')
                # These peers supply the initial IRC structure and energy.
                if name not in NAMES and name not in ('energy', 'geomtrace', 'geomtrace-input', 'geomtrace-flush'):
                    continue
                data = block.text.encode('latin1')
                record = invoke(tree, name, data, rt, work)
                if name in NAMES:
                    counts[name] = counts.get(name, 0) + 1
                    yield source + '/' + str(block.begin_line) + '/' + name, name, record
            assert counts, source
    for label, name, data, rt, initial in adversarial():
        if selected is not None and label != selected:
            continue
        with tempfile.TemporaryDirectory(prefix='ecce-g16a-') as tmp:
            work = Path(tmp)
            for filename, body in initial.items():
                (work / filename).write_bytes(body)
            yield label, name, invoke(tree, name, data, rt, work)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--capture', type=Path)
    ap.add_argument('--artifacts', type=Path)
    ap.add_argument('--case', help='one named adversarial case; an unknown name fails')
    ap.add_argument('--golden', type=Path, default=GOLDEN)
    args = ap.parse_args()
    if args.capture:
        for name in NAMES:
            path = args.capture / 'scripts/parsers' / ('gaussian-16.' + name)
            assert path.read_bytes().split(b'\n', 1)[0].endswith(b'perl'), path
    actual, streams, counts = {}, {}, {}
    for label, name, record in cases((args.capture or REPO).resolve(), args.case):
        assert label not in actual, label
        actual[label] = record
        counts[name] = counts.get(name, 0) + 1
        streams.setdefault(name, bytearray()).extend(
            (json.dumps([label, record], sort_keys=True) + '\n').encode('ascii'))
    assert actual, 'no cases selected'
    if args.case is None:
        assert set(counts) == set(NAMES), counts
    if args.case is None:
        clean = [r for k, r in actual.items() if k.startswith('tests/parsers/fixtures/gaussian-16/h2o_optfreq.log/')]
        decoy = [r for k, r in actual.items() if k.startswith('tests/parsers/fixtures/gaussian-16/h2o_optfreq_a_bytes.log/')]
        assert clean and clean == decoy, 'decoy differs from clean sibling'
    if args.artifacts:
        args.artifacts.mkdir(parents=True, exist_ok=True)
        for name, data in streams.items():
            (args.artifacts / (name + '.records')).write_bytes(data)
    if args.capture:
        args.golden.write_text(json.dumps(actual, sort_keys=True, indent=1) + '\n', encoding='utf-8')
        print('CAPTURE original Perl: %d cases' % len(actual))
    else:
        expected = json.loads(args.golden.read_text(encoding='utf-8'))
        if args.case is not None:
            expected = {k: v for k, v in expected.items() if k == args.case}
        assert set(actual) == set(expected), 'case set differs from Perl golden'
        # The spin densities came after the port: compare what Perl knew.
        for label, record in actual.items():
            if label.endswith('/mulliken') or label.startswith('mulliken/'):
                record['stdout'] = record['stdout'].partition(b'key: SPINMOM'.hex())[0]
            # So did the counterpoise corrected total (ECPTOTAL).
            if label.endswith('/counterpoise') or label.startswith('counterpoise/'):
                record['stdout'] = re.sub(rb'^key: ECPTOTAL\n(?:.*\n)*?END\n', b'',
                                          bytes.fromhex(record['stdout'])).hex()
        failures = [label for label in actual if actual[label] != expected[label]]
        for label in failures[:20]:
            print('FAIL', label, '\n expected', expected[label], '\n actual', actual[label])
        assert not failures, '%d byte-contract failures' % len(failures)
        print('PASS %d cases: stdout, stderr, rc, and every side file match original Perl' % len(actual))
    for name in sorted(counts):
        print('%s %s: %d cases' % ('CAPTURE' if args.capture else 'PASS', name, counts[name]))
    return 0


if __name__ == '__main__':
    sys.exit(main())
