#!/usr/bin/env python3
"""ECCE-SE as a code: input written, checked, run, output parsed and imported.

    ecce_code_test.py ECCE-SE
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
    # The generator puts its result in the template's place, so it gets a copy.
    made = Path(work, 'a.tpl')
    made.write_bytes((PARSERS / 'eccese.tpl').read_bytes())
    said = script('ai.eccese', '-p', '-f', '-n', 'a', '-t', 'a.tpl', cwd=work)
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
    for runtype, word in (('Energy', 'energy'), ('Geometry', 'optimize'), ('Vibration', 'frequency'),
                          ('Conformer Search', 'conformers'), ('Protonation Sites', 'protonate'),
                          ('Tautomers', 'tautomerize'), ('Solvation Shell', 'solvate')):
        text, said = deck(work, runtype)
        check('\nruntype %s\n' % word in text, runtype + ' in the input', text + said)
    text, said = deck(work, 'Solvation Shell', 1, 'ES.Runtype.ECCESE.ShellSolvent:\tMethanol\nES.Runtype.ECCESE.ShellCount:\t4\n')
    check('\nshell_solvent methanol\n' in text and '\nnsolv 4\n' in text, 'the shell settings in the input', text + said)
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

    def run(name, *arguments):
        done = subprocess.run([sys.argv[1], *arguments], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        Path(work, name).write_bytes(done.stdout.replace(b'\r\n', b'\n'))
        return done.returncode, keys(Path(work, name))

    # Solvent: from the dialog's settings to the results and back.
    def wet(name, choice, more=''):
        text, said = deck(work, 'Energy', extra='ES.Theory.ECCESE.Solvent:\t%s\n%s' % (choice, more))
        os.replace(Path(work, 'a.sein'), Path(work, name + '.sein'))
        return text, script('verifyinput', '-f', name + '.sein', '-c', 'ECCE-SE', cwd=work), said
    text, report, said = wet('gas', 'None')
    check('solvent' not in text and 'epsilon' not in text, 'gas phase: no solvent line', text + said)
    energy = {'gas': float(run('gas.seout', 'gas.sein')[1]['TE'][-1][0])}
    for name, choice, more, line, model in (
            ('water', 'Water', '', 'solvent water', 'CPCM, Water'), ('dmso', 'DMSO', '', 'solvent dmso', 'CPCM, DMSO'),
            ('own', 'Custom', 'ES.Theory.ECCESE.Epsilon:\t4.5\n', 'epsilon 4.5', 'CPCM, ε = 4.5')):
        text, report, said = wet(name, choice, more)
        check(line in text.splitlines() and 'BAD' not in report, name + ': the input names the solvent', text + report + said)
        rc, got = run(name + '.seout', name + '.sein')
        energy[name] = float(got['TE'][-1][0])
        printed = Path(work, name + '.seout').read_text(encoding='utf-8')
        check(rc == 0 and 'EPCM' in got and 'SOLVMODEL' in got and 'solvent_model ' + model in printed,
              name + ': polarisation energy and model', sorted(got))
        script('ECCE-SE.expt', name + '.seout', cwd=work)
        param = Path(work, name + '.param').read_text()
        check('ES.Theory.ECCESE.Solvent:\t' + choice in param and more in param, name + ': the import keeps the solvent', param)
    check(energy['water'] < energy['dmso'] < energy['own'] < energy['gas'] - .004, 'the energy falls with the dielectric constant', energy)
    # Glycine: a zwitterion in water; in the gas phase the proton moves to the oxygen.
    glycine = ('N -1.2 .6 .05\nC 0 -.27 0\nC 1.33 .52 .02\nO 1.28 1.76 .1\nO 2.36 -.17 -.08\nH -1.05 1.62 .12\n'
               'H -1.8 .4 .86\nH -1.76 .46 -.8\nH -.07 -.92 .87\nH -.06 -.9 -.89\n')
    for name, extra, bonds in (('gly-gas', '', 2), ('gly-water', 'solvent water\n', 3)):
        Path(work, name + '.sein').write_text('runtype optimize\n%sgeometry\n%send\n' % (extra, glycine))
        rc, got = run(name + '.seout', name + '.sein')
        rows = re.search(r'begin atoms.*\n([\s\S]*?)end atoms', Path(work, name + '.seout').read_text()).group(1).splitlines()
        places = [(row.split()[1], [float(x) for x in row.split()[3:6]]) for row in rows]
        near = sum(1 for s, x in places if s == 'H' and sum((a - b) ** 2 for a, b in zip(x, places[0][1])) < 1.25 ** 2)
        check(rc == 0 and near == bonds, '%s: %d hydrogen atoms on nitrogen' % (name, bonds), near)
    # What the program refuses, the Input Checker names first.
    for name, head, atom, words in (('both', 'solvent water\nepsilon 4\n', 'He', 'both solvent and epsilon'),
                                    ('iron', 'solvent water\n', 'Fe', 'no radius for Fe'),
                                    ('name', 'solvent brine\n', 'He', 'solvent takes one of')):
        Path(work, name + '.sein').write_text('%sgeometry\n%s 0 0 0\nend\n' % (head, atom))
        report = script('verifyinput', '-f', name + '.sein', '-c', 'ECCE-SE', cwd=work)
        rc, got = run(name + '.seout', name + '.sein')
        check(rc == 1 and 'TE' not in got and words in report, 'refused: ' + words, report)

    # Conformers: the ensemble as Properties > Conformers and ScanPoint::finalFrame read it.
    chain = [('C', -1.9, .1, 0), ('C', -.6, -.7, 0), ('C', .6, .25, 0), ('C', 1.9, -.55, 0), ('H', -2.77, -.56, 0),
             ('H', -1.95, .74, .88), ('H', -1.95, .74, -.88), ('H', -.57, -1.34, .88), ('H', -.57, -1.34, -.88),
             ('H', .57, .89, .88), ('H', .57, .89, -.88), ('H', 2.77, .11, 0), ('H', 1.95, -1.19, .88), ('H', 1.95, -1.19, -.88)]
    propanol = chain[:3] + [('O', 1.8, -.5, 0), ('H', 2.55, .1, 0)] + chain[4:11]
    results = {}
    for name, atoms, count in (('butane', chain, 2), ('propanol', propanol, 5)):
        rows = '\n'.join('%s %s %s %s' % atom for atom in atoms)
        Path(work, name + '.sein').write_text('runtype conformers\nconf_window 30\nconf_starts 50\ngeometry\n%s\nend\n' % rows)
        report = script('verifyinput', '-f', name + '.sein', '-c', 'ECCE-SE', cwd=work)
        check('BAD' not in report, name + ': the Input Checker accepts a search', report)
        rc, got = run(name + '.seout', name + '.sein')
        results[name] = Path(work, name + '.seout').read_text()
        relative = [float(x[0]) for x in got.get('CONFREL', [])]
        check(rc == 0 and len(relative) == count == len(got.get('GEOMTRACE', [])) and relative[0] == 0
              and relative == sorted(relative), '%s: %d conformers, the lowest first' % (name, count), relative)
        check(len(got.get('TE', [])) == 1 and len(got['MULLIKEN'][-1]) == len(atoms), name + ': results of the lowest', sorted(got))
        if name == 'butane':
            check(2 < relative[-1] * 4.184 < 3, 'butane: gauche above anti by 2 to 3 kJ/mol', relative)
            table = re.findall(r'^\d+ -\S+ \S+ \S+ ([12]) \S+$', results[name], re.M)
            check(table == ['1', '2'] and 'mirror images count as one' in results[name], 'gauche is a pair of mirror images', table)
    # A meso compound: its gauche shapes are mirror images in spite of the two stereocentres.
    meso = [('C', -0.51, 1.44, 0.00), ('C', 0.00, 0.00, 0.00), ('C', 1.53, 0.00, 0.00),
            ('C', 2.05, -1.44, 0.00), ('F', -0.45, -0.66, 1.14), ('H', -0.35, -0.52, -0.89),
            ('F', 1.98, 0.66, -1.14), ('H', 1.88, 0.52, 0.89), ('H', -0.15, 1.96, -0.89),
            ('H', -1.60, 1.45, -0.00), ('H', -0.15, 1.96, 0.89), ('H', 1.70, -1.96, -0.89),
            ('H', 3.14, -1.44, 0.00), ('H', 1.70, -1.96, 0.89)]
    Path(work, 'meso.sein').write_text('runtype conformers\nconf_window 30\ngeometry\n%s\nend\n'
                                       % '\n'.join('%s %s %s %s' % atom for atom in meso))
    rc, got = run('meso.seout', 'meso.sein')
    table = re.findall(r'^\d+ -\S+ \S+ \S+ ([12]) (\S+)$', Path(work, 'meso.seout').read_text(), re.M)
    check(rc == 0 and [x[0] for x in table] == ['1', '2'] and .06 < float(table[1][1]) < .08,
          'meso-2,3-difluorobutane: gauche counts twice', table)
    # Isotope masses beyond krypton: HI, measured 2309 cm-1 (harmonic).
    Path(work, 'hi.xyz').write_text('2\n\nH 0 0 0\nI 0 0 1.6\n')
    rc, got = run('hi.seout', 'hi.xyz', '--opt', '--hess')
    text = Path(work, 'hi.seout').read_text()
    rows = re.search(r'^begin vibrations.*\n((?:.*\n)*?)end vibrations', text, re.M)
    last = float(rows.group(1).split('\n')[-2].split()[1]) if rc == 0 and rows else 0
    check(2280 < last < 2460, 'the frequency of HI', (rc, last, text[-300:]))
    script('ECCE-SE.expt', 'butane.seout', cwd=work)
    param = Path(work, 'butane.param').read_text()
    check('RunType:\tConformer Search' in param and 'ConformerWindow:\t30' in param and 'ConformerStarts:\t50' in param,
          'the import keeps the search', param)
    # The same result on any number of threads, and with random starts too.
    Path(work, 'few.sein').write_text(Path(work, 'propanol.sein').read_text().replace('starts 50', 'starts 6'))
    for name in ('propanol', 'few'):
        outputs = []
        for threads in '1', '3':
            done = subprocess.run([sys.argv[1], name + '.sein'], cwd=work, stdout=subprocess.PIPE,
                                  env=dict(os.environ, OMP_NUM_THREADS=threads))
            text = done.stdout.decode().replace('\r\n', '\n')
            outputs.append(text[text.index('begin rotors'):text.index('begin atoms')])
        check(outputs[0] == outputs[1], name + ': the same with 1 and 3 threads')
    check('conformer_sampling random' in outputs[0], 'random starts above the limit')

    # Open shells, an ion and a metal: electrons counted from the occupations, frequencies as a cross-check.
    Path(work, 'methyl.xyz').write_text('4\n\nC 0 0 0\nH 1.08 0 0.1\nH -0.54 0.935 0\nH -0.54 -0.935 0\n')
    Path(work, 'oxygen.xyz').write_text('2\n\nO 0 0 0\nO 0 0 1.25\n')
    Path(work, 'ammonium.xyz').write_text('5\n\nN 0 0 0\nH .6 .6 .6\nH -.6 -.6 .6\nH -.6 .6 -.6\nH .6 -.6 -.6\n')
    ring = [(1.21, 1.65), (2.29, 1.65)]
    Path(work, 'ferrocene.xyz').write_text('21\n\nFe 0 0 0\n' + ''.join(
        '%s %.5f %.5f %.5f\n' % (s, r * math.cos(k * 0.4 * math.pi), r * math.sin(k * 0.4 * math.pi), side * z)
        for side in (1, -1) for s, (r, z) in zip('CH', ring) for k in range(5)))
    for name, options, electrons, single, linear in (
            ('methyl', ['--uhf', '1'], 7, 1, 0), ('oxygen', ['--uhf', '2'], 12, 2, 1),
            ('ammonium', ['--chrg', '1'], 8, 0, 0), ('ferrocene', [], 58, 0, 0)):
        rc, got = run(name + '.seout', name + '.xyz', '--opt', '--hess', *options)
        filled = [float(x) for x in got['ORBOCC'][-1]]
        check(rc == 0 and abs(sum(filled) - electrons) < 1e-6 and sum(abs(x - 1) < 1e-6 for x in filled) == single,
              name + ': electrons and unpaired ones', filled)
        real = [float(x) for x in got['VIBFREQ'][-1] if abs(float(x)) > 1]
        check(len(real) == 3 * len(got['MULLIKEN'][-1]) - 6 + linear and min(real) > 0, name + ': a minimum', real)
        script('ECCE-SE.expt', name + '.seout', cwd=work)
        param = Path(work, name + '.param').read_text()
        check('Charge:\t%d\n' % (name == 'ammonium') in param and 'Multiplicity:\t%d\n' % (single + 1) in param,
              name + ': charge and multiplicity in the import', param)

    # A cycle that never settles gives no energy, charges or orbitals.
    Path(work, 'b.sein').write_text('runtype optfreq\nscf_maxcycles 3\ngeometry\nO 0 0 0\nH .9 0 .1\nH -.2 .95 0\nend\n')
    rc, got = run('b.seout', 'b.sein')
    text = Path(work, 'b.seout').read_text()
    check(rc == 2 and '\nnot_converged charges\nend_of_output\n' in text and not got, 'unconverged charges give no result', text)

    # Cut off in the third step: the two whole steps, and no final energy.
    whole = output.read_text()
    third = whole.index('opt_step 3')
    Path(work, 'cut.seout').write_text(whole[:whole.index('begin geometry', third) + 90])
    got = keys(Path(work, 'cut.seout'))
    check('TE' not in got and 'ORBENG' not in got and 'VIBFREQ' not in got and len(got['GEOMTRACE']) == 2,
          'a run cut off has its whole steps and no result', {k: len(v) for k, v in got.items()})
    script('ECCE-SE.expt', 'cut.seout', cwd=work)
    frag = Path(work, 'cut.frag')
    check(frag.exists() and 'num_atoms:\t3\n' in frag.read_text(), 'and can be imported with its last structure')
    deck(work, 'Energy', 2)
    report = script('verifyinput', '-f', 'a.sein', '-c', 'ECCE-SE', cwd=work)
    check('does not fit' in report, 'a wrong multiplicity is found', report)
sys.exit(1 if failed else 0)
