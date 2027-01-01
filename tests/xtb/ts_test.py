#!/usr/bin/env python3
"""ECCE-SE transition states (#1547): the inputs ai.eccese writes, the Input
Checker, and the engine's TS search, IRC, held coordinates and scan.

    ts_test.py ECCE-SE
"""
import math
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

failures = []


def failed():
    return len(failures)


def check(ok, what, detail=''):
    if not ok:
        failures.append(what)
    print('ok  ' if ok else 'FAIL', what, '' if ok else detail)


def script(name, *args, cwd):
    done = subprocess.run([sys.executable, str(PARSERS / name), *args], cwd=cwd, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, env=dict(os.environ, PATH=str(PARSERS) + os.pathsep + os.environ['PATH']))
    return done.stdout.decode()


def deck(work, runtype, extra='', con=False):
    Path(work, 'a.param').write_text('title:\tw\nCategory:\tSE\nTheory:\tGFN2-xTB\nRunType:\t%s\nCharge:\t0\n'
                                     'ES.ChemSys.Multiplicity:\t1\n%s' % (runtype, extra))
    Path(work, 'a.frag').write_text('title:\tw\ntype:\tmolecule\ncharge:\t0\nnum_atoms:\t3\natom_info:\tsymbol cart\n'
                                    'atom_list:\n O 0 0 0\n H 0.9 0 0.1\n H -0.2 0.95 0\n')
    made = Path(work, 'a.tpl')
    made.write_bytes((PARSERS / 'eccese.tpl').read_bytes())
    said = script('ai.eccese', '-p', '-f', *(['-c'] if con else []), '-n', 'a', '-t', 'a.tpl', cwd=work)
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

EXE = os.path.abspath(sys.argv[1])
# Butadiene + ethene, both forming C-C bonds (1-5 and 4-6) near 2.2 angstrom.
DA = '''C -1.45 0 0
C -0.70 1.18 0
C 0.70 1.18 0
C 1.45 0 0
C -0.69 -0.5 2.0
C 0.69 -0.5 2.0
H -2.37 -0.33 0
H -1.24 -1.04 0
H -1.24 2.27 0
H 1.24 2.27 0
H 1.24 -1.04 0
H 2.37 -0.33 0
H -1.24 0.43 2.0
H -1.24 -1.43 2.0
H 1.24 0.43 2.0
H 1.24 -1.43 2.0
'''


def run(work, name, text):
    Path(work, name + '.sein').write_text(text)
    done = subprocess.run([EXE, name + '.sein'], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    Path(work, name + '.seout').write_bytes(done.stdout.replace(b'\r\n', b'\n'))
    return done.returncode, done.stdout.decode(), keys(Path(work, name + '.seout'))


def atoms(out, block='atoms', first=3):
    rows = re.findall(r'begin %s\b[^\n]*\n(.*?)end %s' % (block, block), out, re.S)[-1].split('\n')
    return [[float(x) for x in r.split()[first:first + 3]] for r in rows if r.strip()]


def torsion(p0, p1, p2, p3):
    sub = lambda a, b: [x - y for x, y in zip(a, b)]
    cross = lambda a, b: [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
    dot = lambda a, b: sum(x * y for x, y in zip(a, b))
    b1, b2, b3 = sub(p1, p0), sub(p2, p1), sub(p3, p2)
    n1, n2 = cross(b1, b2), cross(b2, b3)
    m = cross(n1, [x / math.sqrt(dot(b2, b2)) for x in b2])
    return math.degrees(math.atan2(dot(m, n2), dot(n1, n2)))


def imaginary(got):
    return [float(f) for f in got.get('VIBFREQ', [[]])[-1] if float(f) < 0]


with tempfile.TemporaryDirectory(prefix='eccese_ts_') as work:
    # The dialog's settings in the input.
    text, said = deck(work, 'Geometry', extra='ES.Runtype.GeomOpt.SearchFor:\tTransition State\n'
                                               'ES.Runtype.TS.Follow:\tbond 1 2\n')
    check('\nruntype ts\n' in text and '\nts_follow bond 1 2\n' in text, 'Find: Transition State is runtype ts', text + said)
    check('BAD' not in script('verifyinput', '-f', 'a.sein', '-c', 'ECCE-SE', cwd=work), 'the Input Checker accepts the TS search')
    text, said = deck(work, 'IRC', extra='ES.Runtype.IRC.MaximumStepsValue:\t30\nES.Runtype.IRC.Direction:\tForward\n')
    check('irc_max_points 30\nirc_step 0.1\nirc_direction forward\n' in text and '\nruntype irc\n' in text, 'the IRC settings', text + said)
    Path(work, 'neb_product.xyz').write_text('3\n\nO 0 0 0\nH 0.95 0 0\nH -0.3 0.9 0.1\n')
    text, said = deck(work, 'Transition State (Two Ends)')
    check(re.search(r'\nreactant\n(.*\n){3}end\nproduct\n  O .*\n(.*\n){2}end\n', text) and 'runtype ts' in text,
          'two ends: the reactant and the product blocks', text + said)
    report = script('verifyinput', '-f', 'a.sein', '-c', 'ECCE-SE', cwd=work)
    check('BAD' not in report, 'the Input Checker accepts two ends', report)
    os.unlink(Path(work, 'neb_product.xyz'))
    con = ('<Constraint type="bond">\n<Value>1.0</Value>\n<Group>0 1</Group>\n</Constraint>\n'
           '<Constraint type="angle">\n<Value>100.0</Value>\n<Group>1 0 2</Group>\n<Scan steps="4" step="5.0"/>\n</Constraint>\n')
    Path(work, 'a.con').write_text(con)
    for runtype, expect in (('Geometry', 'constraints\n  bond 1 2 1.0\nend\nscan\n  angle 2 1 3 100.0 120 5\nend\n'),
                            ('Energy', 'end\nscan\n  angle 2 1 3 100.0 120 5\nend\n')):
        text, said = deck(work, runtype, con=True)
        check(text.endswith(expect), runtype + ': held coordinates and scan', text + said)
        report = script('verifyinput', '-f', 'a.sein', '-c', 'ECCE-SE', cwd=work)
        check('BAD' not in report, runtype + ': the Input Checker accepts them', report)
        rc, out, got = run(work, 'scan' + runtype, text)
        values = [float(v) for v in got.get('SCANCOORD', [[]])[-1]]
        check(rc == 0 and len(got.get('SCANGEOM', [])) == 5 and [round(v) for v in values] == [100, 105, 110, 115, 120],
              runtype + ': five scan points the Viewer reads', (rc, values, out[-300:]))
    os.unlink(Path(work, 'a.con'))
    text, said = deck(work, 'Energy')
    check(text.endswith('multiplicity 1\n##Settings##\ngeometry\n  O      0.000000000     0.000000000     0.000000000\n'
                        '  H      0.900000000     0.000000000     0.100000000\n'
                        '  H     -0.200000000     0.950000000     0.000000000\nend\n'), 'an energy input is as before', text)

    # Diels-Alder: the same saddle point from a guess and from the two ends.
    head = 'runtype %s\ncharge 0\nmultiplicity 1\n'
    rc, out, got = run(work, 'held', head % 'optimize' + 'constraints\nbond 1 5 2.2\nbond 4 6 2.2\nend\ngeometry\n' + DA + 'end\n')
    guess = atoms(out)
    check(rc == 0 and abs(math.dist(guess[0], guess[4]) - 2.2) < 1e-3, 'held distances', out[-300:])
    geo = ''.join('%s %.6f %.6f %.6f\n' % (s, *x) for s, x in zip(re.findall(r'^(\S+)', DA, re.M), guess))
    rc, out, got = run(work, 'ts', head % 'ts' + 'geometry\n' + geo + 'end\n')
    ts = atoms(out)
    d = (math.dist(ts[0], ts[4]), math.dist(ts[3], ts[5]))
    check(rc == 0 and len(imaginary(got)) == 1 and all(2.25 < x < 2.38 for x in d), 'TS from the guess: one imaginary mode, C-C %.3f %.3f' % d,
          (rc, imaginary(got), out[-300:]))
    shifted = lambda h: DA.replace(' 2.0\n', ' %s\n' % h)
    rc1, out1, _ = run(work, 'reac', head % 'optimize' + 'geometry\n' + shifted('4.2') + 'end\n')
    rc2, out2, _ = run(work, 'prod', head % 'optimize' + 'geometry\n' + shifted('1.62').replace('-0.5 1.62', '-0.3 1.62') + 'end\n')
    ends = ''
    for name, out_ in (('reactant', out1), ('product', out2)):
        ends += name + '\n' + ''.join('%s %.6f %.6f %.6f\n' % (s, *x) for s, x in zip(re.findall(r'^(\S+)', DA, re.M), atoms(out_))) + 'end\n'
    rc, out, got = run(work, 'ends', head % 'ts' + ends)
    two = atoms(out)
    check(rc == 0 and len(imaginary(got)) == 1 and abs(math.dist(two[0], two[4]) - d[0]) < 0.01 and 'ts_note the imaginary mode leads' in out
          and 'ts_path' in out, 'TS from reactant and product: the same saddle point', (rc, imaginary(got), out[-400:]))
    # IRC of HCN -> HNC: one end has H on carbon, the other on nitrogen.
    rc, out, got = run(work, 'hcn', 'runtype ts\ngeometry\nC 0 0 0\nN 1.18 0 0\nH 0.5 1.1 0\nend\n')
    check(rc == 0 and len(imaginary(got)) == 1, 'HCN: one imaginary mode', out[-300:])
    hcn = ''.join('%s %.6f %.6f %.6f\n' % (s, *x) for s, x in zip('CNH', atoms(out)))
    rc, out, got = run(work, 'irc', 'runtype irc\nirc_max_points 100\ngeometry\n' + hcn + 'end\n')
    path = re.findall(r'begin irc_geometry[^\n]*\n(.*?)end irc_geometry', out, re.S)
    ch = [math.dist(*[[float(v) for v in r.split()[2:5]] for r in p.strip().split('\n')][0::2]) for p in (path[0], path[-1])]
    check(rc == 0 and len(got.get('IRCGEOM', [])) == len(path) > 10 and len(got.get('IRCENERGY', [[]])[-1]) == len(path)
          and min(ch) < 1.1 < 2.0 < max(ch), 'IRC from HNC to HCN, read as the Viewer reads it', (rc, ch, out[-300:]))
    # Claisen rearrangement of allyl vinyl ether (C1-C6 forms, O3-C4 breaks)
    # from the conformers nearest the chair, each optimised on its own: their
    # torsions differ, and the search must still end at the chair saddle.
    ENDS = Path(__file__).resolve().parent / 'ts_ends'
    block = lambda name, f: name + '\n' + '\n'.join((ENDS / f).read_text().splitlines()[2:]) + '\nend\n'
    rc, out, got = run(work, 'claisen', head % 'ts' + block('reactant', 'claisen-reactant-chair.xyz')
                       + block('product', 'claisen-product-chair.xyz'))
    ts = atoms(out)
    d = (math.dist(ts[0], ts[5]), math.dist(ts[2], ts[3]))
    e_r = float((ENDS / 'claisen-reactant-chair.xyz').read_text().splitlines()[1].split()[1])
    e_ts = float(re.findall(r'^energy_total (\S+)', out, re.M)[-1]) if 'energy_total' in out else 0.0
    barrier = (e_ts - e_r) * 627.5095
    # A chair: the six ring torsions alternate in sign (a boat has two near zero).
    ring = [torsion(*(ts[(i + k) % 6] for k in range(4))) for i in range(6)]
    chair = all(abs(t) > 30 and t * ring[(i + 1) % 6] < 0 for i, t in enumerate(ring))
    check(rc == 0 and len(imaginary(got)) == 1 and 1.7 < d[0] < 2.4 and 1.5 < d[1] < 2.3 and chair and 12 < barrier < 35
          and 'ts_note the imaginary mode leads' in out and 'ts_warning' not in out,
          'Claisen from chair-nearest ends: C1-C6 %.2f, O3-C4 %.2f A, barrier %.1f kcal/mol, ring torsions %s'
          % (*d, barrier, ' '.join('%.0f' % t for t in ring)), (rc, imaginary(got), out[-600:]))
    # Extended conformers: the reacting atoms more than 5 A apart are named.
    rc, out, _ = run(work, 'claisen_far', head % 'ts' + 'maxsteps 1\n' + block('reactant', 'claisen-reactant-extended.xyz')
                     + block('product', 'claisen-product-extended.xyz'))
    check('ts_warning the ends are too far apart: C1 and C6' in out, 'Claisen from extended ends: too far apart, said so',
          out[:1500])
    # What ecce-se refuses.
    for wrong in ('runtype ts\nconstraints\nbond 1 2\nend\n', 'runtype frequency\nscan\nbond 1 2 1 2 3\nend\n',
                  'runtype energy\nreactant\nC 0 0 0\nend\nproduct\nC 1 0 0\nend\n'):
        rc, out, _ = run(work, 'wrong', wrong + 'geometry\nC 0 0 0\nN 1.18 0 0\nH 0.5 1.1 0\nend\n')
        check(rc != 0 and 'end_of_output' not in out, 'refused: ' + wrong.split('\n')[1], out[-200:])
print('FAILED' if failed() else 'all passed')
sys.exit(1 if failed() else 0)
