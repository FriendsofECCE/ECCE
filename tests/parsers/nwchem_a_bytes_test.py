#!/usr/bin/env python3
"""Byte records anchored to the original NWChem part A Perl parsers."""
import os
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from eccejobmonitor_sim import read_desc, replay

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SCRIPTS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')
NAMES = 'activeelectrons cp dipole edens efg efield egradvec emp2 esp ezeropt fermi geomtrace latvec mlknshell mulliken null quadpole'.split()
ARGS = ['.', 'Energy', 'SCF', 'RHF', '0']
GOLDEN = HERE / 'expected/nwchem-a-bytes.json'
MUTATIONS = [('nbsp', b'\xc2\xa0'), ('digit', b'\xd9\xa3'),
             ('word', b'\xc3\x85'), ('overflow', b'*****'),
             ('prefix', b'3x'), ('empty', b''), ('stray', b'\xff')]


def fixture_cases():
    # Fixtures made after the Perl was retired have no Perl answer.
    newer = {'h2o_dft_optfreq.eprint', 'h2o_opt_scf_failed.eprint'}
    paths = sorted(p for p in (HERE / 'fixtures/nwchem').glob('*.eprint') if p.name not in newer)
    paths += [REPO / 'data/client/examples/getting-started/nwchem-methane/methane.eprint']
    for descname in ('nwchem.desc', 'metadyn.desc', 'nwchemmd.desc'):
        desc = read_desc(str(SCRIPTS / descname))
        for path in paths:
            variants = [('clean', path.read_bytes())]
            if path.name == 'h2o_prop.eprint':
                # Outside any block: an anchored Begin must ignore this decoy.
                variants.append(('bytes', b'\xc2\xa0task_property efg%begin%atom name \xc3\x85 \xd9\xa3 ***** 3x \xff\n' + path.read_bytes()))
            for variant, data in variants:
                with tempfile.TemporaryDirectory(prefix='ecce-nwchem-replay-') as work:
                    fixture = Path(work, path.name)
                    fixture.write_bytes(data)
                    result = replay(desc, str(fixture))
                assert result.runaway is None, (descname, str(path), result.runaway)
                for entry in desc.live_entries():
                    if entry.script not in ['nwchem.' + n for n in NAMES]:
                        continue
                    for i, block in enumerate(result.delivered_for(entry)):
                        data = block.text.encode('utf-8').replace(b'\xef\xbf\xbd', b'\xff')
                        args = list(ARGS)
                        if 'opt' in path.stem:
                            args[1] = 'Geometry'
                        if path.stem == 'cp_h2o':
                            args[1] = 'Car-Parrinello'
                        # [TGRADCPVEC][EGRADVEC] keeps the Perl golden name TGRADCPVEC.
                        section = entry.type.replace('][EGRADVEC', '') if entry.type == 'TGRADCPVEC][EGRADVEC' else entry.type
                        name = 'real/{}/{}/{}/{}/{}/{}'.format(descname, path.stem, variant, section, entry.script, i)
                        yield name, entry.script, data, args, {}
    # File= bypasses the live replayer and sends the complete .q file.
    yield 'real/esp-q', 'nwchem.esp', (HERE / 'fixtures/nwchem/h2o_esp.q').read_bytes(), ARGS, {}


def crafted_cases():
    templates = {
        'activeelectrons': b'task_energy mp2%begin%number of active beta electrons%1%int\n4\ntask end\n',
        'cp': b'task_car-parrinello%begin%total energy%1%double\n-1.234567890123456\ntask end\n',
        'dipole': b'task_energy mp2%begin%dipole%3%double\n1.234567890123456 -2 3\ntask end\n',
        'edens': b'header\ntask_property%begin%Total electron density\n1.234567890123456\nEldensities%end%exit\n',
        'efg': b'task_property efg%begin%atom name\nO\ntask_property efg%begin%EFG tensor\n1 2 3\n4 5 6\n7 8 9\ntask_property efg%begin%EFG asymmetry\n0.5\ntask_property efg%begin%EFG eigenvalues\n1 2 3\n',
        'efield': b'header\ntask_property%begin%EField components\n1.234567890123456 -2 3\nEField\n',
        'egradvec': b'task_gradient%begin%total gradient%3 1%double\n1.234567890123456 -2 3\ntask end\n',
        'emp2': b'task_energy%begin%mp2\n-1.234567890123456\ntask end\n',
        'esp': b'1 2\n1 O 0 0 -0.5 0.5\n',
        'ezeropt': b'task%begin%zpe\n1.234567890123456\ntask end\n',
        'fermi': b'header\ntask_property%begin%fermi contact\n1.234567890123456\nfermi_contact%end%exit\n',
        'geomtrace': b'task_gradient%begin%cartesian coordinates%3 1%double\n1.234567890123456 -2 3\ntask end\n',
        'latvec': b'task_gradient%begin%lattice vectors%3 3%double\n1 2 3\n4 5 6\n7 8 9\nlattice end\n',
        'mlknshell': b'task_energy%begin%charges%3%double\n-0.5 0.25 0.25\ntask end\n',
        'mulliken': b'task_energy%begin%charges%3%double\n-0.5 0.25 0.25\ntask end\n',
        'null': b'any input\n',
        'quadpole': b'1.234567890123456 2 3 4 5 6\ntask end\n',
    }
    sites = [(script, script, data) for script, data in templates.items()]
    for label in (b'total kinetic', b'potential energy', b'electron kinetic',
                  b'ion kinetic', b'time', b'orbital gradient norm', b'gradient norm'):
        sites.append(('cp-' + label.decode().replace(' ', '-'), 'cp',
                      templates['cp'].replace(b'total energy', label)))
    for label in (b'ccsd(t)', b'ccsd+t(ccsd)', b'total ccsd energy'):
        sites.append(('emp2-' + label.decode().replace(' ', '-'), 'emp2',
                      templates['emp2'].replace(b'mp2', label)))
    for label in (b'cart', b'total gradient'):
        sites.append(('geomtrace-stop-' + label.decode().replace(' ', '-'),
                      'geomtrace', templates['geomtrace'].replace(b'task end', label)))
    sites.append(('mlknshell-end', 'mlknshell', templates['mlknshell'].replace(b'task end', b'end')))
    sites.append(('quadpole-end', 'quadpole', templates['quadpole'].replace(b'task end', b'end')))
    sites.append(('egradvec-cp', 'egradvec', templates['egradvec'].replace(b'task_gradient', b'task_car-parrinello')))
    for site_name, script, data in sites:
        sentinel = b'EFG\n' if script == 'efg' else b''
        yield 'crafted/{}/clean'.format(site_name), 'nwchem.' + script, data + sentinel, ARGS, {}
        # Mutate every line, field, and separator independently. Compound label
        # fields are also split at '%' so the count captures are exercised.
        rows = data.splitlines(keepends=True)
        for rowindex, row in enumerate(rows):
            tokens = row.rstrip(b'\n').replace(b'%', b' % ').split(b' ')
            for label, value in MUTATIONS:
                changes = [('leading', value + row)]
                for i in range(len(tokens)):
                    changed = tokens[:i] + [value] + tokens[i + 1:]
                    changes.append(('field-{}'.format(i), b' '.join(changed).replace(b' % ', b'%') + b'\n'))
                for i in range(1, len(tokens)):
                    changes.append(('space-{}'.format(i), (b' '.join(tokens[:i]) + value + b' '.join(tokens[i:])).replace(b' % ', b'%') + b'\n'))
                for site, changed in changes:
                    case = b''.join(rows[:rowindex] + [changed] + rows[rowindex + 1:]) + sentinel
                    yield 'crafted/{}/row-{}/{}/{}'.format(site_name, rowindex, site, label), 'nwchem.' + script, case, ARGS, {}
        for ending in (b'', b'\r\n', b'\r'):
            yield 'ending/{}/{}'.format(site_name, ending.hex()), 'nwchem.' + script, (data + sentinel.rstrip(b'\n') + ending if sentinel else data.rstrip(b'\n') + ending), ARGS, {}
        if script != 'efg':
            yield 'empty/' + site_name, 'nwchem.' + script, b'', ARGS, {}
    for script in ('geomtrace', 'latvec', 'egradvec'):
        for task in (b'task_gradient', b'task_energy', b'task_car-parrinello', b'CAR-PARRINELLO'):
            for runtype in ('Geometry', 'GeoVib', 'Gradient', 'Car-Parrinello', 'Energy'):
                args = ARGS[:]
                args[1] = runtype
                data = templates[script].replace(b'task_gradient', task)
                yield 'dispatch/{}/{}/{}'.format(script, task.decode('ascii'), runtype), 'nwchem.' + script, data, args, {}
    for label in (b'total energy', b'total kinetic', b'potential energy', b'electron kinetic', b'ion kinetic', b'time', b'orbital gradient norm', b'gradient norm'):
        yield 'cp-label/' + label.decode(), 'nwchem.cp', b'task%begin%' + label + b'\n3\n', ARGS, {}
    for label in (b'mp2', b'MP2', b'ccsd(t)', b'ccsd+t(ccsd)', b'total ccsd energy'):
        yield 'emp2-label/' + label.decode(), 'nwchem.emp2', b'task%begin%' + label + b'\n3\n', ARGS, {}
    for script, data in (
            ('dipole', b'task_energy%begin%dipole\n-0.0 -0 0\n'),
            ('quadpole', b'-0.0 -0 0 1 2 3\n'),
            ('ezeropt', b'-0.0\n')):
        yield 'signed-zero/' + script, 'nwchem.' + script, data, ARGS, {}
    for columns in range(1, 6):
        data = ('1 %d\n1 O 0 0 ' % columns).encode() + b' '.join([b'.5'] * columns) + b'\n'
        yield 'esp-columns/' + str(columns), 'nwchem.esp', data, ARGS, {}
    for count in (0, 1, 9, 10, 11, 20):
        for script in ('mulliken', 'mlknshell'):
            data = b'charges%%%d%%\n' % count + b' '.join([b'.5'] * count) + b'\ntask\n'
            yield 'wrapping/{}/{}'.format(script, count), 'nwchem.' + script, data, ARGS, {}


def perl_expected(script, golden):
    # Deliberate divergence: nwchem.egradvec writes EGRADVEC after every
    # Car-Parrinello TGRADCPVEC block (so the Energy Gradient panel shows the
    # last step). Perl wrote only the TGRADCPVEC block, so each one is followed
    # by a copy keyed EGRADVEC.
    if script != 'nwchem.egradvec' or 'key: TGRADCPVEC\n' not in golden['stdout']:
        return golden
    stdout = re.sub(r'(key: TGRADCPVEC\n.*?END\n)',
                    lambda m: m.group(1) + m.group(1).replace('key: TGRADCPVEC', 'key: EGRADVEC'),
                    golden['stdout'], flags=re.S)
    # Second divergence: TGRADCPVEC's size has the frame count its class needs; Perl's was refused.
    stdout = stdout.replace('key: TGRADCPVEC\nsize:\n', 'key: TGRADCPVEC\nsize:\n1 ')
    return dict(golden, stdout=stdout)


def cases():
    return list(fixture_cases()) + list(crafted_cases())


def run(case, scripts=SCRIPTS, interpreter=None):
    name, script, data, args, initial = case
    with tempfile.TemporaryDirectory(prefix='ecce-nwchem-a-') as work:
        cmd = [str(scripts / script)] + args
        if interpreter:
            cmd.insert(0, interpreter)
        proc = subprocess.run(cmd, input=data, cwd=work, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, timeout=5)
        files = {str(p.relative_to(work)): p.read_bytes().decode('latin1')
                 for p in sorted(Path(work).rglob('*')) if p.is_file()}
        return dict(stdout=proc.stdout.decode('latin1'), stderr=proc.stderr.decode('latin1'),
                    rc=proc.returncode, files=files)


def main():
    with open(str(GOLDEN), encoding='utf-8', errors='replace') as stream:
        golden = json.load(stream)
    inputs = cases()
    assert inputs and len(inputs) == len(golden), (len(inputs), len(golden))
    assert len(set(c[0] for c in inputs)) == len(inputs)
    counts = {}
    for case in inputs:
        name, script = case[:2]
        actual = run(case, interpreter=sys.executable)
        expected = perl_expected(script, golden[name])
        assert actual == expected, '{}: {}\nactual: {!r}\nPerl: {!r}'.format(script, name, actual, expected)
        counts[script] = counts.get(script, 0) + 1
    decoys = [name for name in golden if '/bytes/' in name]
    assert decoys
    for name in decoys:
        assert golden[name] == golden[name.replace('/bytes/', '/clean/')], name
    assert set(counts) == set('nwchem.' + n for n in NAMES)
    for script, count in sorted(counts.items()):
        print('PASS {}: {} Perl-anchored stdout/stderr/rc/file comparisons'.format(script, count))
    return 0


if __name__ == '__main__':
    sys.exit(main())
