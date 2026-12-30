#!/usr/bin/env python3
"""Perl-anchored byte parity for ECCE-QM and EcceImport helper scripts.

--capture TREE uses TREE's original Perl; --artifacts DIR keeps every feed,
stdout, stderr, status, and written file for cmp/sha256sum evidence.
"""
import argparse
import json
from pathlib import Path
import sys
import tempfile

from eccejobmonitor_sim import read_desc, replay
from g16_c_bytes_test import run
import cases

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SCRIPTS = REPO / 'scripts/parsers'
GOLDEN = HERE / 'expected/ecceqm-bytes.json'
NAMES = ('ecceqm.parse', 'ecceqm.launchpp', 'ecceimport.all',
         'ecceimport.geomtrace', 'prettyInput')
TOKENS = (b'\xc2\xa0', b'\xd9\xa3', b'\xc3\x85', b'*****', b'3x', b'', b'\xff')
ARGS = ('.', 'GeoVib', 'SCF', 'RHF', '0')


def feeds():
    sources = [(c['name'], c['desc'], HERE / 'fixtures' / c['fixture'], c['parse_args'])
               for c in cases.CASES if c['desc'] == 'ecceqm.desc'
               # BONDORDER is newer than the Perl the answers come from.
               and not c['fixture'].startswith('bondorders/')
               # Fixtures made after the Perl was retired have no Perl answer.
               and c['fixture'] not in ('ecceqm/h2o_opt_scf.qmout', 'ecceqm/h2o_optfreq_early.qmout',
                                        'ecceqm/h2co_tda.qmout', 'ecceqm/nh2_tda.qmout', 'ecceqm/h2o_full.qmout',
                                        'ecceqm/h2o_mp2.qmout', 'ecceqm/h2o_pbe0_xc_parts.qmout',
                                        'ecceqm/h2o_refine.qmout')]
    sources += [('example-' + name, 'ecceqm.desc', REPO / path, ARGS)
                for name, path in (
                    ('energy', 'data/client/examples/organic/bonding-in-hydrocarbons/ecceqm-ethane/ethane.qmout'),
                    ('scan', 'data/client/examples/organic/conformations/ecceqm-butane-scan/butane_scan.qmout'),
                    ('irc', 'data/client/examples/organic/keto-enol-tautomerism/ecceqm-keto_enol_ts/keto_enol_ts.qmout'))]
    sources += [('import-' + version, 'ecceimport' + version + '.desc',
                 HERE / 'fixtures/ecceimport/trace.eimp', ARGS) for version in ('0.1', '0.2')]
    sources += [('bytes-' + name, 'ecceqm.desc',
                 HERE / ('fixtures/ecceqm/symmetry_bytes_' + name + '.qmout'), ARGS)
                for name in ('clean', 'decoy')]
    with tempfile.TemporaryDirectory(prefix='ecce-qm-replay-') as tmp:
        for name, desc_name, source, argv in sources:
            # Latin1 envelopes raw bytes through the text-only descriptor replayer.
            path = Path(tmp) / 'feed'
            path.write_text(source.read_bytes().decode('latin1'), encoding='utf-8')
            result = replay(read_desc(str(SCRIPTS / desc_name)), str(path))
            count = 0
            for i, block in enumerate(result.blocks):
                if block.delivered and block.entry.script in NAMES:
                    count += 1
                    yield '{}-{}'.format(name, i), block.entry.script, argv, block.text.encode('latin1')
            assert count, 'no feeds from ' + name


def inputs():
    for item in feeds():
        yield item
    for source in ('ecceqm/h2o_hf.qmin', 'ecceqm/h2o_freq.qmin', 'ecceqm/h2o_hf.qmout'):
        yield 'pretty-real-' + source.replace('/', '-'), NAMES[4], (), (HERE / 'fixtures' / source).read_bytes()
    scalars = ('energy_total', 'energy_nuclear', 'energy_one_electron', 'energy_coulomb',
               'energy_exchange_hf', 'energy_xc', 'energy_dispersion', 'solvation_energy',
               'solvent_model', 'energy_step', 'zero_point_energy', 'thermal_energy',
               'enthalpy', 'entropy_ts', 'gibbs_energy', 'thermo_temperature',
               'symmetry_number', 'thermo_pressure_atm', 's_squared', 'wall_seconds',
               'dipole_origin', 'virtual_orbitals', 'virtual_orbitals_note', 'localisation_skipped')
    for name in scalars:
        head = name.encode('ascii')
        for j, token in enumerate(TOKENS):
            # Anchoring, ASCII whitespace, numeric/string value and trailing bytes.
            for site, data in (('leading', token + head + b' 3\n'),
                               ('keyword-suffix', head + token + b' 3\n'),
                               ('separator', head + token + b'3\n'),
                               ('value', head + b' ' + token + b'\n'),
                               ('suffix', head + b' 3' + token + b'\n')):
                yield '{}-{}-{}'.format(name, site, j), NAMES[0], ARGS, data
    blocks = {
        'geometry': b'1 H 1 2 3', 'scan_geometry': b'1 H 1 2 3',
        'irc_geometry': b'1 H 1 2 3', 'gradient': b'1 H 1 2 3',
        'scan_table': b'1 2 3 yes', 'irc_table': b'1 2 3',
        'vibrations': b'1 2 3', 'raman': b'1 2 3',
        'polarizability': b'1 2 3', 'normal_modes': b'1 2 3 4',
        'atoms': b'1 H 1 2 3 4 5', 'charges loewdin': b'1 H 3',
        'charges chelpg': b'1 H 3', 'charges mk': b'1 H 3',
        'localised_orbitals alpha': b'1 2 3 label with spaces',
        'localised_mo_coefficients alpha': b'1 2 3 4',
        'point_orbitals alpha': b'1 2 3', 'point_mo_coefficients alpha': b'1 2 3',
        'orbitals alpha': b'1 2 3', 'mo_coefficients alpha': b'1 2 3'}
    for name, row in blocks.items():
        head = b'begin ' + name.encode('ascii')
        for j, token in enumerate(TOKENS):
            word = name.split(' ')[0].encode('ascii')
            variants = [('leading', token + head, row, b'end'),
                        ('boundary', b'begin ' + word + token, row, b'end'),
                        ('word', head.rsplit(b' ', 1)[0] + b' ' + token, row, b'end'),
                        ('row-leading', head, token + row, b'end'),
                        ('end-boundary', head, row, b'end' + token),
                        ('end-leading', head, row, token + b'end')]
            for index in range(len(row.split(b' '))):
                cells = row.split(b' ')
                cells[index] = token
                variants.append(('field-' + str(index), head, b' '.join(cells), b'end'))
            for site, header, body, end in variants:
                data = header + b'\n' + body + b'\n' + body + b'\n' + body + b'\n' + end + b'\n9 8 7\n'
                yield '{}-{}-{}'.format(name.replace(' ', '-'), site, j), NAMES[0], ARGS, data
        for suffix in (b' unit bond', b' unit angstrom', b' unit angle', b' unit\xc2\xa0bond'):
            yield name.replace(' ', '-') + '-unit-' + suffix.hex(), NAMES[0], ARGS, head + suffix + b'\n' + row + b'\nend\n'
        if b'alpha' in head:
            for spin in (b'beta', b'restricted'):
                yield name.replace(' ', '-') + '-' + spin.decode(), NAMES[0], ARGS, head.replace(b'alpha', spin) + b'\n' + row + b'\nend\n'
        yield name.replace(' ', '-') + '-no-lf', NAMES[0], ARGS, head + b'\n' + row
    for j, token in enumerate(TOKENS):
        for site, header in (('space', b'begin scan_table unit' + token + b'bond'),
                             ('word', b'begin scan_table unit ' + token)):
            yield 'scan-unit-{}-{}'.format(site, j), NAMES[0], ARGS, header + b'\n1 2 3\nend\n'
        for index in range(3):
            row = [b'1', b'2', b'3']
            row[index] = token
            yield 'dipole-{}-{}'.format(index, j), NAMES[0], ARGS, b'dipole_debye ' + b' '.join(row) + b'\n'
        for script in NAMES[2:4]:
            for site in ('leading', 'atom', 'x', 'y', 'z', 'close', 'count', 'title'):
                row = [b'H', b'1', b'2', b'3']
                if site in ('atom', 'x', 'y', 'z'):
                    row[('atom', 'x', 'y', 'z').index(site)] = token
                data = (b'Geometry {\n' + (token if site == 'count' else b'1') + b'\n' +
                        (token if site == 'title' else b'title') + b'\n' +
                        (token if site == 'leading' else b'') + b' '.join(row) + b'\n' +
                        (token if site == 'close' else b'') + b'}\n')
                yield '{}-{}-{}'.format(script, site, j), script, ARGS, data
        for name in ('TotalEnergy', 'Pressure', 'Temperature', 'Time', 'Kinetic', 'Potential'):
            for site, data in (('name', token + name.encode() + b' 1\n'),
                               ('value', name.encode() + b' ' + token + b'\n'),
                               ('space', name.encode() + token + b'1\n'),
                               ('chop', name.encode() + b' ' + token)):
                yield '{}-{}-{}'.format(name, site, j), NAMES[2], ARGS, data
        for site, data in (('blank', b'a\n\n' + token + b'\n\nb\n'),
                           ('suffix', b'a\n\n' + token), ('crlf', b'a\r\n\r\n' + token + b'\r\n')):
            yield 'pretty-{}-{}'.format(site, j), NAMES[4], (), data
        yield 'launch-option-' + str(j), NAMES[1], ('-' + token.decode('utf-8', 'surrogateescape'),), b''
    for i, argv in enumerate(((), ('-v',), ('-p', 'postParams'), ('-vpfile',), ('-p',),
                              ('--', '-v'), ('arg', '-v'), ('-zv',), ('-p', '-v'))):
        yield 'launch-' + str(i), NAMES[1], argv, b''
    for script in NAMES:
        yield 'empty-' + script, script, (), b''
    yield 'normal-modes-short-later-row', NAMES[0], ARGS, b'begin normal_modes\n1 2 3 4 5 6 7\n2 3\nend\n'
    # Width and ragged-mode cases exercise Perl's labels, fractional atom counts,
    # slices containing undefined cells, and the 6/8-column wrapping rules.
    for name, row in (('normal_modes', b'1 2 3'), ('normal_modes', b'1 2 3 4 5'),
                      ('mo_coefficients alpha', b'1 2 3 4 5 6 7 8 9')):
        yield 'ragged-' + row.hex(), NAMES[0], ARGS, b'begin ' + name.encode() + b'\n' + (row + b'\n') * 8 + b'9 1\nend\n'


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--capture', type=Path)
    ap.add_argument('--artifacts', type=Path)
    ap.add_argument('--golden', type=Path, default=GOLDEN)
    ap.add_argument('--case', action='append', help='run only the named byte cases')
    args = ap.parse_args()
    expected = {} if args.capture else json.loads(args.golden.read_text(encoding='ascii'))
    if args.case:
        expected = {k: v for k, v in expected.items() if k in args.case}
    actual, failures, counts = {}, [], dict.fromkeys(NAMES, 0)
    for name, script, argv, data in inputs():
        if args.case and name not in args.case:
            continue
        assert name not in actual, name
        result = run(args.capture.resolve() if args.capture else REPO,
                     'perl' if args.capture else sys.executable, script, argv, data, {})
        actual[name] = result
        counts[script] += 1
        if args.artifacts:
            target = args.artifacts / name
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
        if not args.capture and result != expected.get(name):
            failures.append(name)
            print('FAIL ' + name, flush=True)
    assert actual and (args.case or all(counts.values())), counts
    if args.case:
        assert set(actual) == set(args.case), 'unknown case'
    print('Cases per script: ' + str(counts))
    if args.capture:
        args.golden.write_text(json.dumps(actual, sort_keys=True, indent=2) + '\n', encoding='ascii')
        print('PASS captured {} original-Perl cases'.format(len(actual)))
    else:
        assert set(actual) == set(expected), 'case set changed'
        assert not failures, '{} byte mismatches'.format(len(failures))
        clean = [v for k, v in actual.items() if k.startswith('bytes-clean-')]
        decoy = [v for k, v in actual.items() if k.startswith('bytes-decoy-')]
        if not args.case or (clean and decoy):
            assert clean == decoy and len(clean) == 1, 'clean/decoy mismatch'
        print('PASS {} cases: stdout, stderr, rc, every written file'.format(len(actual)))
        if clean and decoy:
            print('PASS clean/decoy identical')
    return 0


if __name__ == '__main__':
    sys.exit(main())
