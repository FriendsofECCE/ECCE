#!/usr/bin/env python3
"""What ECCE reads from an ecce-pw output (#1189): eccepw.desc and eccepw.parse.

    tests/pw/ecce_results_test.py [--program ecce-pw] [--update]

The outputs in ecce_golden/*.epwout are runs of the inputs beside them; --program
runs these again and checks the new outputs too, --update stores them. Expected
values are read here a second way, by plain searches in the whole text.
"""
import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
PARSERS = REPO / 'scripts/parsers'
sys.dont_write_bytecode = True
sys.path[:0] = [str(HERE.parent / 'lammps'), str(HERE.parent / 'parsers'), str(HERE)]
from systems import Checker                                              # noqa: E402
from eccejobmonitor_sim import read_desc, replay, run_parser  # noqa: E402

CASES = ('si-energy', 'si-d3', 'si-bands', 'si-dos', 'si-dos-sites', 'si-vib', 'si-relax', 'al-cell', 'fe-spin')
BOHR = 0.529177210903
check = Checker()


def near(a, b, limit=1e-6):
    return len(a) == len(b) and all(abs(x - y) <= limit for x, y in zip(a, b))


def properties(output):
    """key -> the records of all calls, each a list of its values."""
    desc, found = read_desc(str(PARSERS / 'eccepw.desc')), {}
    result = replay(desc, str(output))
    for entry in desc.live_entries():
        for block in result.delivered_for(entry):
            text = run_parser(str(PARSERS), entry, block)
            text = text[0] if isinstance(text, tuple) else text
            for m in re.finditer(r'^key: (\S+)\nsize:\n(.*?)\n(.*?)values:\n(.*?)\n(?:units:.*?)?END$', text, re.M | re.S):
                if m[1] == 'VERSION':
                    found.setdefault(m[1], []).append((m[4], m[3]))
                    continue
                values = [float(v) for v in m[4].replace('units:', '').split()]
                size = 1
                for n in m[2].split():
                    size *= int(n)
                check(size == len(values), '%s: as many values as its size says' % m[1], m[0][:300])
                found.setdefault(m[1], []).append((values, m[3]))
    return found


def numbers(text, form):
    return [float(v) for v in re.findall(form, text, re.M)]


def last(found, key):
    return found[key][-1][0] if key in found else []


def output_checks(name, path):
    text, found = path.read_text(), properties(path)

    def same(key, expected, limit=1e-6):
        check(near(last(found, key), expected, limit), '%s: %s' % (name, key), (last(found, key)[:9], expected[:9]))

    version = re.findall(r'^Program version +(\S+)$', text, re.M)
    check([v for v, _ in found.get('VERSION', [])] == ['ecce-pw ' + v for v in version] and version,
          name + ': VERSION', (found.get('VERSION'), version))
    same('TE', numbers(text, r'^  TOTAL ENERGY +(\S+)')[-1:])
    same('EDISP', numbers(text, r'^  dispersion D3\(BJ\) +(\S+)'), 1e-9)
    table = re.findall(r'^ +\d+ +(-\d+\.\d{10}) +(\d\.\d{3}e\S+) ', text, re.M)
    for key, column in (('EWVEC', 0), ('DELTAE', 1)):
        check(near([r[0][0] for r in found.get(key, [])], [float(t[column]) for t in table]) and table,
              '%s: %s has every iteration' % (name, key))
    same('ETIME', numbers(text, r'^Wall time (\S+)'))
    same('EFERMI', numbers(text, r'^Fermi levels? +(\S+)'))
    same('HLGAP', numbers(text, r'^Gap at these k +(\S+)'))
    same('BANDGAP', numbers(text, r'^  band gap +(\S+)'))
    same('PRESSURE', numbers(text, r'^Pressure +(\S+)'))
    edges = re.findall(r'^  highest filled level on this grid +(\S+) eV, lowest empty level +(\S+) eV', text, re.M)
    same('VALENCETOP', [float(e[0]) for e in edges])
    same('CONDUCTIONBOTTOM', [float(e[1]) for e in edges])
    stress = re.findall(r'^  [xyz] +\S+ +\S+ +\S+ +(\S+) +(\S+) +(\S+)$', text, re.M)
    same('STRESS', [float(v) for row in stress for v in row])
    forces = re.search(r'^Forces \(Hartree.*?\n(.*?)End of forces', text, re.M | re.S)
    same('EGRADVEC', [-float(v) for row in forces[1].splitlines() for v in row.split()[2:5]] if forces else [])
    same('TOTALMAG', numbers(text, r'^Total magnetisation +(\S+)'))
    same('ABSMAG', numbers(text, r'^Absolute magnetisation +(\S+)'))
    # With spin the levels are stored for spin up only.
    text = re.sub(r'^Spin down\n.*?(?=^Fermi level|^Highest filled|^WARNING)', '', text, flags=re.M | re.S).replace('Spin up\n', '')
    weights = numbers(text, r'^k +\d+ .*weight +(\S+)')
    same('KPOINTS', [float(v) for row in re.findall(r'^k +\d+ +(\S+) +(\S+) +(\S+) +weight +(\S+)', text, re.M) for v in row])
    part = text[text.index('\nBand energies'):text.index('\nEnergy per cell')]
    same('KEIGEN', [float(v) for row in re.findall(r'^ +(-?\d+\.\d{5}(?: +-?\d+\.\d{5})*)$', part, re.M) for v in row.split()])
    check(weights and len(last(found, 'KEIGEN')) % len(weights) == 0, name + ': as many levels at every k')

    steps = re.findall(r'^Relaxation step +\d+ +accepted\n.*?^End of step', text, re.M | re.S)
    check([len(found.get(k, [])) for k in ('TEVEC', 'GEOMTRACE', 'LATTICEVEC')] == [len(steps)] * 3,
          '%s: %d frames, each with energy and cell' % (name, len(steps)))
    for step, energy, places, cell in zip(steps, *(found.get(k, []) for k in ('TEVEC', 'GEOMTRACE', 'LATTICEVEC'))):
        a = [float(v) * BOHR for v in re.search(r'lattice \(bohr\)\n((?:.*\n){3})', step)[1].split()]
        x = []
        for row in re.findall(r'^    [A-Z][a-z]? +(\S+) +(\S+) +(\S+) ', step, re.M):
            f = [float(v) for v in row]
            x += [f[0] * a[j] + f[1] * a[3 + j] + f[2] * a[6 + j] for j in range(3)]
        check(near(energy[0], numbers(step, r'^  energy +(\S+)')) and near(cell[0], a) and near(places[0], x) and x,
              name + ': a frame is that of its step')

    corners = re.findall(r'^path +\d+ +\S+ +\S+ +\S+ +\S+ +(\S+)$', text, re.M)
    filled = re.findall(r'^Band structure: .*?(\d+) filled', text, re.M)
    check(last(found, 'BANDFILL') == [float(v) for v in filled], name + ': BANDFILL', (last(found, 'BANDFILL'), filled))
    if '-bands' in name:
        labels = found['BANDPATH'][-1][1].split('rowlabels:\n')[1].split('\n')[0].split()
        check(labels == corners and 'Gamma' in ' '.join(labels).replace('G ', 'Gamma '), name + ': labels of the path', labels[:12])
        part = text[text.index('\nBand structure:'):text.index('\nEnd of band structure')]
        same('BANDS', [float(v) for row in re.findall(r'^ +(-?\d+\.\d{5}(?: +-?\d+\.\d{5})*)$', part, re.M) for v in row.split()])
    else:
        check('BANDS' not in found, name + ': no path')

    part = re.search(r'^Density of states: [^\n]*\n[^\n]*\n(.*?)^End of density of states', text, re.M | re.S)
    if part:
        blocks = re.split(r'^(?:Spin (?:up|down)|Parts.*?):.*\n', part[1], flags=re.M)
        rows = [[float(v) for v in r.split()] for r in blocks[0].splitlines()]
        got = last(found, 'DOS')
        check(near(got, [v for r in rows for v in r], 1e-6) and got, name + ': DOS', (got[:6], rows[:2]))
        check(found['DOS'][-1][1].count('Density') == 1, name + ': DOS columns')
        spins = '\nSpin up: energy' in text
        check(('DOSALPHA' in found) == spins == ('DOSBETA' in found), name + ': tables of each spin if there are two')
        if spins:
            both = [a + b if i % 3 else a for i, (a, b) in enumerate(zip(last(found, 'DOSALPHA'), last(found, 'DOSBETA')))]
            check(near(both, got, 3e-6), name + ': both spins add up to DOS')
        projected = [b for b in blocks if b.startswith(' Energy')]
        check(('DOSELEMENT' in found) == bool(projected) and ('DOSELEMENTBETA' in found) == (len(projected) == 2), name + ': tables of the sites')
        if projected:
            columns = projected[0].split('\n')[0].split()[:-1]
            check(found['DOSELEMENT'][-1][1].split('columnlabels:\n')[1].split('\n')[0].split() == columns, name + ': a column per site and shell')
            tables = [[[float(v) for v in r.split()] for r in b.splitlines()[1:]] for b in projected]
            wanted = [v for a in zip(*tables) for v in [a[0][0]] + [sum(x) for x in zip(*(r[1:-1] for r in a))]]
            check(near(last(found, 'DOSELEMENT'), wanted, 3e-6) and wanted, name + ': states of the sites')
    else:
        check('DOS' not in found, name + ': no DOS')

    part = re.search(r'^Vibrations \(cm-1\).*?^End of vibrations', text, re.M | re.S)
    if part:
        wanted = [float(v) for v in re.findall(r'^Mode +\d+ +(\S+)', part[0], re.M)]
        check(near(last(found, 'VIBFREQ'), wanted, 1e-6) and wanted[-1] > 100, name + ': VIBFREQ', wanted)
        moved = [float(v) for r in re.findall(r'^ +\d+ \S+ +(\S+) +(\S+) +(\S+)$', part[0], re.M) for v in r]
        check(near(last(found, 'VIB'), moved, 1e-6) and len(moved) == len(wanted) ** 2, name + ': VIB', moved[:6])
    else:
        check('VIB' not in found, name + ': no vibrations')

    # The Progress entries: each regular line is there, with its limits.
    lines = (PARSERS / 'eccepw.desc').read_text().split('[PROGRESS]')[1:]
    seen = {re.search(r'^(?:Remember|Progress)=(.*)', e, re.M)[1]: re.findall(re.search(r'^Begin=(.*)', e, re.M)[1], text, re.M)
            for e in lines}
    check(len(seen.pop('scflimit')) == 1 and len(seen['scf cycle=$1 energy=$2 scferr=$3/{scflimit}']) == len(table),
          name + ': the SCF limit and every cycle in the Progress box')
    relaxed = [k for k in seen if k.startswith('opt') and k != 'opt converged=no' or k.endswith('limit')]
    for key in relaxed:
        wanted = 'relax' in name or name.startswith('al-cell')
        if key in ('slimit', 'opt stress=$1/{slimit}'):
            wanted = name.startswith('al-cell')
        check(bool(seen[key]) == wanted, '%s: Progress, %s' % (name, key))


def imported(name):
    """ECCE-PW.expt reads the setup back: the input generator makes the same input of it."""
    golden, output = ((HERE / 'ecce_golden' / (name + end)).read_text() for end in ('.epwin', '.epwout'))
    with tempfile.TemporaryDirectory(prefix='eccepw_') as top:
        run = Path(top) / 'x.epwout'
        run.write_text(output)
        for command in (['ECCE-PW.expt', 'x.epwout'], ['ai.eccepw', '-p', '-f', '-n', 'x', '-t', 'x.epwin']):
            (Path(top) / 'x.epwin').write_bytes((PARSERS / 'eccepw.tpl').read_bytes())
            proc = subprocess.run([sys.executable, str(PARSERS / command[0])] + command[1:], cwd=top,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
            if not check(proc.returncode == 0, '%s: %s' % (name, command[0]), proc.stdout):
                return
        param, made = (Path(top) / 'x.param').read_text(), (Path(top) / 'x.epwin').read_text()

    def setup(text):
        return [line for line in text[:text.index('\nlattice')].splitlines() if not re.match('title|#', line)]

    check(setup(made) == setup(golden), name + ': the imported setup makes the same input', (setup(made), setup(golden)))
    places = [float(v) for v in re.findall(r'-?\d+\.\d+', made[made.index('\nlattice'):])]
    steps = output.split(' accepted\n')[1:]
    if steps:
        cell = [float(v) * BOHR for v in re.search(r'lattice \(bohr\)\n((?:.*\n){3})', steps[-1])[1].split()]
        check(near(places[:9], cell, 2e-6), name + ': the cell is that of the last accepted step', (places[:9], cell))
    else:
        wanted = [float(v) for v in re.findall(r'-?\d+\.\d+', golden[golden.index('\nlattice'):])]
        check(near(places, wanted, 2e-6), name + ': the imported crystal', (places, wanted))
    fields = dict(f.split('=') for f in re.search(r'^EditorFields:\t(.*)', param, re.M)[1].split())
    keys = [k for k in re.findall(r'^(ES\.\S+):', param, re.M) if k != 'ES.ChemSys.Multiplicity']
    dialogs = ''.join(f.read_text() for f in (REPO / 'scripts/codereg').glob('eccepw*.dlg'))
    kinds = {'combo': 'menu', 'check': 'toggle', 'int': 'integer', 'float': 'float', 'text': 'text'}
    types = {k: kinds.get(w) for w, k in re.findall(r'^(\w+) name=(\S+)', dialogs, re.M) if w in kinds}
    check(sorted(fields) == sorted(keys) and all(types.get(k) == v for k, v in fields.items()),
          name + ': every setting is a field of the dialogs, with its type', (fields, keys))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--program')
    parser.add_argument('--update', action='store_true')
    args = parser.parse_args()
    for name in CASES:
        stored = HERE / 'ecce_golden' / (name + '.epwout')
        if args.program:
            from ecce_input_test import calculate
            with tempfile.TemporaryDirectory(prefix='eccepw_') as top:
                code, out, took = calculate(str(Path(args.program).resolve()), Path(top) / 'run',
                                            (HERE / 'ecce_golden' / (name + '.epwin')).read_text(), True)
                new = Path(top) / 'new.epwout'
                new.write_text(out)
                if check(code == 0, '%s: ecce-pw, %.1f s' % (name, took), out[-500:]):
                    output_checks(name + ' (new)', new)
                    if args.update:
                        stored.write_text(out)
        output_checks(name, stored)
        imported(name)
    # An SCF that did not converge has the same tables under another heading.
    with tempfile.TemporaryDirectory(prefix='eccepw_') as top:
        bad = Path(top) / 'bad.epwout'
        text = (HERE / 'ecce_golden/si-energy.epwout').read_text()
        bad.write_text(re.sub(r'^converged in (\d+) iterations', r'NOT CONVERGED after \1 iterations: no result', text, flags=re.M))
        check(not {'TE', 'KEIGEN', 'HLGAP'} & set(properties(bad)), 'nothing is read of an SCF that did not converge')
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
