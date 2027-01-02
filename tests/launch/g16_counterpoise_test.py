#!/usr/bin/env python3
"""Gaussian 16 native counterpoise decks and stored water-dimer log (#1091).

--offline checks decks and replays the fixture through the monitor descriptor.
--offline also replays a log with the fragment steps: only the full complex gives
TE, ESCF and the orbitals.
--run-g16 EXE runs the generated B3LYP/def2-SVP deck and writes a trimmed fixture.
Run under the site's compute scheduler when using --run-g16.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
PARSERS = REPO / 'scripts/parsers'
sys.path.insert(0, str(HERE))
import counterpoise_test as cp
sys.path.insert(0, str(REPO / 'tests/parsers'))
from eccejobmonitor_sim import read_desc, replay, run_parser, parse_parser_output

FIXTURE = REPO / 'tests/data/g16_water_dimer_counterpoise.txt'


def generate(work, enabled=True, ids=(1, 2), states=((0, 1), (0, 1)),
             runtype="Energy", own=False):
    cp.writeFiles(str(work), 'dimer', 'gauss16', counterpoise=enabled)
    param = work / 'dimer.param'
    # This fixture exercises B3LYP without a dispersion option.
    param.write_text(
        'title: Water dimer\nannotation: Water dimer counterpoise\nMemorySize: 1\n'
        'Category: DFT\nTheory: RDFT\nRunType: Energy\nCharge: 0\n'
        'ChemSys.Multiplicity: 1\nES.Theory.DFT.XCFunctionals: B3LYP (hybrid)\n'
        + ('ES.Runtype.Counterpoise: 1\n' if enabled else '')
        + ('ES.Runtype.CounterpoiseOwn: 1\n' if own else ''))
    param.write_text(param.read_text().replace('RunType: Energy', 'RunType: ' + runtype))
    frag = work / 'dimer.frag'
    if enabled:
        s = frag.read_text().split('fragment_states:')[0]
        s += 'fragment_states: 2\n' + ''.join('%d %d %d\n' % (i, *st)
                                                   for i, st in zip(ids, states))
        s += 'atom_fragment_list:\n' + ''.join('%d\n' % i for i in (ids[0],)*3 + (ids[1],)*3)
        frag.write_text(s)
    env = dict(os.environ, ECCE_HOME=str(REPO))
    with (work / 'dimer.gbs').open() as inp:
        basis = subprocess.run([sys.executable, str(PARSERS / 'std2Gaussian-16')],
                               stdin=inp, capture_output=True, env=env, check=True)
    (work / 'dimer.basis').write_bytes(basis.stdout)
    shutil.copy(PARSERS / 'g16.tpl', work / 'dimer.tpl')
    result = subprocess.run([sys.executable, str(PARSERS / 'ai.gauss16'), '-p', '-f', '-b',
                             '-n', 'dimer', '-t', 'dimer.tpl'],
                            cwd=work, env=env, capture_output=True, text=True)
    return result, (work / 'dimer.tpl').read_text()


def parser_check(work, path=FIXTURE):
    desc = read_desc(str(PARSERS / 'gaussian-16.desc'))
    result = replay(desc, str(path))
    assert not result.ambiguous, result.ambiguous
    records = {}
    for entry in desc.live_entries():
        if entry.script != 'gaussian-16.counterpoise':
            continue
        blocks = result.delivered_for(entry)
        assert len(blocks) == 1, 'counterpoise summary must reach its parser'
        out, err, rc = run_parser(str(PARSERS), entry, blocks[0],
                                  ('.', 'Energy', 'DFT', 'B3LYP', '0'), workdir=str(work))
        assert rc == 0, err
        records = {r['key']: r['flat'] for r in parse_parser_output(out)}
    assert set(records) == {'ECPTOTAL', 'EINTCP', 'EINTRAW', 'EBSSE', 'CPTABLE'}, records
    log = path.read_text()
    raw, corrected = map(float, re.search(
        r'complexation energy =\s*([-\d.]+) kcal/mole \(raw\)\s*'
        r'complexation energy =\s*([-\d.]+) kcal/mole \(corrected\)', log).groups())
    bsse = float(re.search(r'BSSE energy =\s*([-\d.]+)', log).group(1))
    total = float(re.search(r'Counterpoise corrected energy =\s*([-\d.]+)', log).group(1))
    fragments = float(re.search(r'sum of fragments =\s*([-\d.]+)', log).group(1))
    for key, want, tol in [('EINTRAW', total - fragments - bsse, 1e-10),
                           ('EINTCP', total - fragments, 1e-10),
                           ('EBSSE', bsse, 1e-10), ('ECPTOTAL', total, 1e-10)]:
        assert records[key]['units'] == 'Hartree'
        assert abs(float(records[key]['values']) - want) < tol, key
    assert abs(float(records['EINTRAW']['values']) * 627.5094740631 - raw) < 0.0051
    assert abs(float(records['EINTCP']['values']) * 627.5094740631 - corrected) < 0.0051
    assert 'kJ/mol' in records['CPTABLE']['values'] and 'kcal/mol' in records['CPTABLE']['values']
    incomplete = subprocess.run([sys.executable, str(PARSERS / 'gaussian-16.counterpoise')],
                                input=log[:log.index('complexation energy')],
                                capture_output=True, text=True, check=True)
    assert not incomplete.stdout, 'an incomplete summary must not publish properties'
    print('PASS Gaussian 16 descriptor/parser: ECPTOTAL, EINTCP, EINTRAW, EBSSE, CPTABLE')


def step(energy, occupied):
    """One SCF step as Gaussian prints it: energy, orbital symmetries, charges."""
    return (' SCF Done:  E(RB3LYP) =  %.9f     A.U. after   10 cycles\n'
            ' Orbital symmetries:\n'
            '       Occupied  %s\n'
            '       Virtual   (A) (A)\n'
            ' The electronic state is 1-A.\n'
            ' Mulliken charges:\n'
            '               1\n'
            '     1  O   -0.650000\n'
            ' Condensed to atoms (all electrons):\n' % (energy, ' '.join(['(A)'] * occupied)))


def fragments_check(work):
    """The fragment steps of a Counterpoise= job reach no entry but the
    counterpoise one, so the stored energies and orbitals are the complex's."""
    summary = FIXTURE.read_text()
    summary = summary[summary.index(' Counterpoise corrected energy'):]
    summary = summary[:summary.index('(corrected)') + len('(corrected)')] + '\n'
    total = float(re.search(r'Counterpoise corrected energy =\s*([-\d.]+)', summary).group(1))
    bsse = float(re.search(r'BSSE energy =\s*([-\d.]+)', summary).group(1))
    full = total - bsse      # Counterpoise=2: corrected = E(complex) + BSSE
    first = ' Counterpoise: doing calculation for fragment   1 using the basis set of the full-system, NewBq=T\n'
    log = (' Counterpoise: doing full-system calculation.\n' + step(full, 10) + first +
           step(-76.36, 5) +
           ' Counterpoise: doing calculation for fragment   2 using the basis set of the fragment.\n' +
           step(-76.35, 5) + summary + ' Normal termination of Gaussian 16.\n')
    path = work / 'cp_fragments.log'
    path.write_text(log)
    fragLine = log.splitlines().index(first.rstrip('\n')) + 1
    desc = read_desc(str(PARSERS / 'gaussian-16.desc'))
    result = replay(desc, str(path))
    assert not result.ambiguous, result.ambiguous
    late, energies, cp = [], [], None
    for entry in desc.live_entries():
        for block in result.delivered_for(entry):
            if entry.script == 'gaussian-16.counterpoise':
                cp = block
            elif block.begin_line > fragLine:
                late.append('%s at line %d' % (entry.type, block.begin_line))
            elif entry.script == 'gaussian-16.energy':
                # gaussian-16.energy emits nothing for an Energy run (TE and ESCF
                # come from the archive then), so check the SCF line it received.
                energies += [float(e) for e in re.findall(r'SCF Done:.*?=\s*([-\d.]+)', block.text)]
    assert not late, 'fragment steps reached other entries: %s' % late
    assert energies and all(abs(e - full) < 1e-6 for e in energies), energies
    assert cp is not None, 'the counterpoise block was not delivered'
    out, err, rc = run_parser(str(PARSERS), [e for e in desc.live_entries()
                                             if e.script == 'gaussian-16.counterpoise'][0],
                              cp, ('.', 'Energy', 'DFT', 'B3LYP', '0'), workdir=str(work))
    records = {r['key']: r['flat'] for r in parse_parser_output(out)}
    assert rc == 0 and abs(float(records['ECPTOTAL']['values']) - total) < 1e-10, records
    print('PASS Gaussian 16 counterpoise: TE/ESCF and orbitals of the complex, fragments left out')


def route_and_archive(route, hf):
    """The route as Gaussian echoes it, with the overlay lines after it (the
    route entry takes four lines), and an archive whose HF= is hf."""
    head = (' ----------------------------------\n %s\n'
            ' ----------------------------------\n'
            ' 1/38=1/1;\n 2/12=2/2;\n 99/5=1,9=1/99;\n'
            ' ----------------------------------\n dimer\n' % route)
    # The archive wraps mid-word; the db parser joins the lines.
    flat = ('1\\1\\GINC-NODE\\SP\\RB3LYP\\def2SVP\\C6H8O2\\USER\\01-Jan-2027\\0\\\\%s\\\\dimer'
            '\\\\0,1\\O,0.,0.,0.\\\\Version=ES64L-G16RevC.01\\HF=%.7f\\RMSD=1.0e-09\\PG=C01 [X(O1)]\\\\@'
            % (route, hf))
    archive = ''.join(' %s\n' % flat[i:i + 70] for i in range(0, len(flat), 70))
    return head, archive + ' Job cpu time:       0 days  0 hours  1 minutes  2.0 seconds.\n' \
        ' Normal termination of Gaussian 16.\n'


def parse_in_order(work, name, log):
    """Run the energy-related parsers on the replayed log in log order, as the
    monitor does; a later value replaces an earlier one.  Returns the stored
    TE/ESCF/ECPTOTAL and the keys each script emitted."""
    path = work / (name + '.log')
    path.write_text(log)
    desc = read_desc(str(PARSERS / 'gaussian-16.desc'))
    result = replay(desc, str(path))
    assert not result.ambiguous, result.ambiguous
    store = work / name
    store.mkdir()
    scripts = ('gaussian-16.routeflag', 'gaussian-16.energy', 'gaussian-16.db',
               'gaussian-16.counterpoise')
    stored, emitted = {}, {s: set() for s in scripts}
    for block in sorted((b for b in result.blocks if b.delivered and b.entry.script in scripts),
                        key=lambda b: b.begin_line):
        out, err, rc = run_parser(str(PARSERS), block.entry, block,
                                  ('.', 'Energy', 'SCF', 'DFT', '0'), workdir=str(store))
        assert rc == 0, err
        records = parse_parser_output(out)
        emitted[block.entry.script].update(r['key'] for r in records)
        stored.update((r['key'], float(r['flat']['values'])) for r in records
                      if r['key'] in ('TE', 'ESCF', 'ECPTOTAL'))
    return stored, emitted


def archive_check(work):
    """An Energy run takes TE/ESCF from the archive, whose HF= is the last
    fragment's in a Counterpoise= job: there they come from the complex's SCF
    step instead, and the archive's are left out."""
    complex_, ghosts, owns = -383.912742028, (-307.486154137, -76.4139992259), \
        (-307.485463415, -76.4094816253)
    total = complex_ - sum(ghosts) + sum(owns)
    frag = ' Counterpoise: doing calculation for fragment   %d using the basis set of the %s\n'
    head, tail = route_and_archive('#P rB3LYP/def2SVP 6D 10F Counterpoise=2 NoSymm', owns[1])
    log = (head + ' Counterpoise: doing full-system calculation.\n' + step(complex_, 30) +
           frag % (1, 'full-system, NewBq=T') + step(ghosts[0], 25) +
           frag % (2, 'full-system, NewBq=T') + step(ghosts[1], 5) +
           frag % (1, 'fragment.') + step(owns[0], 25) +
           frag % (2, 'fragment.') + step(owns[1], 5) +
           ' Counterpoise corrected energy = %19.12f\n' % total +
           '                   BSSE energy = %19.12f\n' % (sum(owns) - sum(ghosts)) +
           '              sum of fragments = %19.12f\n' % sum(owns) +
           '           complexation energy =     -11.17 kcal/mole (raw)\n'
           '           complexation energy =      -7.90 kcal/mole (corrected)\n' + tail)
    stored, emitted = parse_in_order(work, 'cp_archive', log)
    assert not emitted['gaussian-16.db'] & {'TE', 'ESCF'}, emitted
    assert set(stored) == {'TE', 'ESCF', 'ECPTOTAL'}, (stored, emitted)
    assert abs(stored['TE'] - complex_) < 1e-8 and abs(stored['ESCF'] - complex_) < 1e-8, stored
    assert abs(stored['ECPTOTAL'] - total) < 1e-9, stored
    # Without Counterpoise= the archive still gives TE/ESCF of an Energy run.
    head, tail = route_and_archive('#P rB3LYP/def2SVP 6D 10F NoSymm', owns[1])
    stored, emitted = parse_in_order(work, 'plain_archive', head + step(owns[1], 5) + tail)
    assert not emitted['gaussian-16.energy'], emitted
    assert set(stored) == {'TE', 'ESCF'}, (stored, emitted)
    assert all(abs(v - owns[1]) < 1e-7 for v in stored.values()), stored
    print('PASS Gaussian 16 Energy run: counterpoise TE/ESCF of the complex, plain from the archive')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--offline', action='store_true')
    ap.add_argument('--run-g16', metavar='EXE')
    args = ap.parse_args()
    cache = REPO / '.test-cache'
    cache.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='g16-cp-', dir=cache) as temp:
        work = Path(temp)
        result, deck = generate(work)
        assert result.returncode == 0, result.stderr
        assert 'Counterpoise=2' in deck and '# ecce-run' not in deck
        assert re.search(r'^0 1 0 1 0 1(?:\s*!.*)?$', deck, re.M), deck
        for f in (1, 2):
            assert len(re.findall(r'^\s*[OH]\(Fragment=%d\)' % f, deck, re.M)) == 3
        if args.run_g16:
            exe = Path(args.run_g16).resolve()
            env = dict(os.environ, GAUSS_EXEDIR=str(exe.parent),
                       g16root=str(exe.parent.parent), GAUSS_SCRDIR=str(work), HOME=str(work))
            with (work / 'full.log').open('w') as out:
                run = subprocess.run([str(exe)], input='%nprocshared=2\n' + deck,
                                     text=True, stdout=out, stderr=subprocess.STDOUT,
                                     cwd=work, env=env)
            log = (work / 'full.log').read_text()
            assert run.returncode == 0 and 'Normal termination' in log, log[-3000:]
            parser_check(work, work / 'full.log')
            # Keep the generated input and native summary for offline parser checks.
            summary = log.index(' Counterpoise corrected energy')
            FIXTURE.parent.mkdir(exist_ok=True)
            trimmed = deck + '\n' + log[summary:log.index(' Leave Link', summary)]
            FIXTURE.write_text('\n'.join(line.rstrip() for line in trimmed.splitlines()) + '\n')
            print('PASS real Gaussian 16 water-dimer B3LYP/def2-SVP run')
        result, with_own = generate(work, own=True)
        assert result.returncode == 0 and with_own == deck
        result, _ = generate(work, runtype='Gradient')
        assert result.returncode != 0 and 'for Energy runs' in result.stderr
        result, plain = generate(work, enabled=False)
        assert result.returncode == 0 and 'Counterpoise=' not in plain and '(Fragment=' not in plain
        result, ionic = generate(work, ids=(7, 42), states=((1, 2), (-1, 2)))
        assert result.returncode == 0, result.stderr
        assert re.search(r'^0 1 1 2 -1 2(?:\s*!.*)?$', ionic, re.M)
        assert '(Fragment=1)' in ionic and '(Fragment=2)' in ionic and '(Fragment=42)' not in ionic
        result, _ = generate(work, states=((1, 2), (0, 1)))
        assert result.returncode != 0 and 'charges add up' in result.stderr
        generate(work, enabled=False)
        with (work / 'dimer.param').open('a') as out:
            out.write('ES.Runtype.Counterpoise: 1\n')
        result = subprocess.run([sys.executable, str(PARSERS / 'ai.gauss16'), '-p', '-f', '-b',
                                 '-n', 'dimer', '-t', 'dimer.tpl'], cwd=work,
                                env=dict(os.environ, ECCE_HOME=str(REPO)), capture_output=True, text=True)
        assert result.returncode != 0 and 'at least two fragments' in result.stderr
        print('PASS Gaussian 16 decks: fragment tags/states, sparse IDs, disabled option, validation')
        parser_check(work)
        fragments_check(work)
        archive_check(work)


if __name__ == '__main__':
    main()
