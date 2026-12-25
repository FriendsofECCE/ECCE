#!/usr/bin/env python3
"""ECCE-SE as a code: input written, checked, run, output parsed and imported.

    ecce_code_test.py ECCE-SE
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PARSERS = REPO / 'scripts/parsers'
sys.path[:0] = [str(REPO / 'tests/parsers'), str(PARSERS)]
from eccejobmonitor_sim import read_desc, replay, run_parser  # noqa: E402

failed = 0


def check(ok, what, detail=''):
    global failed
    failed += not ok
    print('ok  ' if ok else 'FAIL', what, '' if ok else detail)


def script(name, *args, cwd):
    done = subprocess.run([sys.executable, str(PARSERS / name), *args], cwd=cwd, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, env=dict(os.environ, PATH=str(PARSERS) + os.pathsep + os.environ['PATH']))
    return done.stdout.decode()


def deck(work, runtype, multiplicity=1, extra=''):
    Path(work, 'a.param').write_text('title:\tw\nCategory:\tSE\nTheory:\tGFN2-xTB\nRunType:\t%s\nCharge:\t0\n'
                                     'ES.ChemSys.Multiplicity:\t%d\n%s' % (runtype, multiplicity, extra))
    Path(work, 'a.frag').write_text('title:\tw\ntype:\tmolecule\ncharge:\t0\nnum_atoms:\t3\natom_info:\tsymbol cart\n'
                                    'atom_list:\n O 0 0 0\n H 0.9 0 0.1\n H -0.2 0.95 0\n')
    said = script('ai.eccese', '-p', '-f', '-n', 'a', '-t', str(PARSERS / 'eccese.tpl'), cwd=work)
    made = Path(work, 'tmpfile')
    text = made.read_text() if made.exists() else ''
    Path(work, 'a.sein').write_text(text)
    return text, said


def keys(output):
    desc, found = read_desc(str(PARSERS / 'eccese.desc')), {}
    result = replay(desc, str(output))
    for entry in desc.live_entries():
        for block in result.delivered_for(entry):
            text = run_parser(str(PARSERS), entry, block)
            text = text[0] if isinstance(text, tuple) else text
            for m in re.finditer(r'^key: (\S+)\n.*?^values:\n(.*?)\n(?:units:.*?)?END$', text, re.M | re.S):
                found.setdefault(m[1], []).append(m[2].split())
    return found


with tempfile.TemporaryDirectory(prefix='eccese_') as work:
    for runtype, word in (('Energy', 'energy'), ('Geometry', 'optimize'), ('Vibration', 'frequency')):
        text, said = deck(work, runtype)
        check('\nruntype %s\n' % word in text, runtype + ' in the input', text + said)
    text, said = deck(work, 'GeoVib', 1, 'ES.Runtype.ECCESE.Convergence:\tTight\nES.Runtype.ECCESE.MaxSteps:\t50\n')
    check('opt_conv tight\nmaxsteps 50\n' in text, 'the settings are in the input', text + said)
    report = script('verifyinput', '-f', 'a.sein', '-c', 'ECCE-SE', cwd=work)
    check('BAD' not in report, 'the Input Checker accepts it', report)
    done = subprocess.run([sys.argv[1], 'a.sein'], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    output = Path(work, 'a.seout')
    output.write_bytes(done.stdout.replace(b'\r\n', b'\n'))
    check(done.returncode == 0, 'it runs', done.stdout[-300:])
    got = keys(output)
    steps = len(got.get('TEVEC', []))
    check(got.get('TE') and abs(float(got['TE'][-1][0]) + 5.0705444) < 1e-5, 'TE', got.get('TE'))
    check(steps > 2 and len(got.get('GEOMTRACE', [])) == steps == len(got.get('EGRADVEC', [])), 'one structure, energy and gradient per step')
    for key, size in (('MULLIKEN', 3), ('ORBENG', 6), ('ORBOCC', 6), ('VIBFREQ', 9), ('VIB', 81), ('DIPOLE', None),
                      ('EGIBBS', 1), ('EZEROPT', 1), ('ENTROPY', 1)):
        check(key in got and size in (None, len(got[key][-1])), key, sorted(got))
    script('ECCE-SE.expt', 'a.seout', cwd=work)
    param = Path(work, 'a.param').read_text()
    check('RunType:\tGeoVib' in param and 'Convergence:\tTight' in param, 'the import keeps the set-up', param)
    deck(work, 'Energy', 2)
    report = script('verifyinput', '-f', 'a.sein', '-c', 'ECCE-SE', cwd=work)
    check('does not fit' in report, 'a wrong multiplicity is found', report)
sys.exit(1 if failed else 0)
