#!/usr/bin/env python3
"""NWChem counterpoise correction: the native bsse block (#178).

    tests/launch/nwchem_counterpoise_test.py

The real ai.nwchem writes the water-dimer deck from a .frag with two fragments;
the deck must carry one `bsse` block with a `mon` line per fragment (1-based
atom numbers), each fragment's charge and multiplicity, before the task line,
and no `# ecce-run` monomer decks: NWChem runs the monomers itself, like
Gaussian 16.  Validation is the shared cpPlan's.  Runtype Details (both the
Python and the native dialog) offer the same tick as the other codes.
No NWChem run.
"""
from pathlib import Path
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
PARSERS = REPO / 'scripts/parsers'
CODEREG = REPO / 'scripts/codereg'
sys.path.insert(0, str(HERE))
import counterpoise_test as cp  # noqa: E402

LABEL = 'Counterpoise correction (structure with 2 or more fragments)'
failures = []


def check(ok, what):
    print('  %s %s' % ('ok  ' if ok else 'FAIL', what), flush=True)
    if not ok:
        failures.append(what)


def generate(work, enabled=True, ids=(1, 2), states=((0, 1), (0, 1)), runtype='Energy',
             category='DFT', theory='RDFT', charge=0, extra=''):
    cp.writeFiles(str(work), 'dimer', 'nwchem', counterpoise=enabled)
    (work / 'dimer.param').write_text(
        'title: dimer\nannotation: Water dimer counterpoise\nMemorySize: 1\n'
        'Category: %s\nTheory: %s\nRunType: %s\nCharge: %d\nChemSys.Multiplicity: 1\n'
        'ES.Theory.DFT.XCFunctionals: B3LYP (hybrid)\n' % (category, theory, runtype, charge)
        + ('ES.Runtype.Counterpoise: 1\n' if enabled else '') + extra)
    frag = work / 'dimer.frag'
    if enabled:
        s = frag.read_text().split('fragment_states:')[0]
        s += 'fragment_states: 2\n' + ''.join('%d %d %d\n' % (i, *st) for i, st in zip(ids, states))
        s += 'atom_fragment_list:\n' + ''.join('%d\n' % i for i in (ids[0],) * 3 + (ids[1],) * 3)
        frag.write_text(s)
    env = dict(os.environ, ECCE_HOME=str(REPO))
    with (work / 'dimer.gbs').open() as inp:
        basis = subprocess.run([sys.executable, str(PARSERS / 'std2NWChem')], stdin=inp,
                               capture_output=True, env=env, check=True)
    (work / 'dimer.basis').write_bytes(basis.stdout)
    shutil.copy(PARSERS / 'nwch.tpl', work / 'dimer.tpl')
    result = subprocess.run([sys.executable, str(PARSERS / 'ai.nwchem'), '-p', '-f', '-b',
                             '-n', 'dimer', '-t', 'dimer.tpl'], cwd=work, env=env,
                            capture_output=True, text=True)
    return result, (work / 'dimer.tpl').read_text()


def bsse(deck):
    m = re.search(r'^bsse\n(.*?)^end\n', deck, re.M | re.S)
    return m.group(1) if m else None


def main():
    cache = REPO / '.test-cache'
    cache.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='nwchem-cp-', dir=cache) as temp:
        work = Path(temp)
        result, deck = generate(work)
        check(result.returncode == 0, 'ai.nwchem wrote the counterpoise deck (%s)' % result.stderr.strip()[-300:])
        block = bsse(deck)
        check(block is not None, 'the deck has a bsse block')
        block = block or ''
        mons = re.findall(r'^\s*mon\s+(\S+)\s+([\d ]+?)\s*$', block, re.M)
        check(mons == [('frag1', '1 2 3'), ('frag2', '4 5 6')],
              'one mon line per fragment with its 1-based atoms (%s)' % mons)
        check(len(re.findall(r'^\s*charge\s+0(\.0*)?\s*$', block, re.M)) == 2
              and len(re.findall(r'^\s*mult\s+1\s*$', block, re.M)) == 2,
              'each fragment: charge 0, mult 1')
        task = re.search(r'^task\s+dft\s+energy', deck, re.M)
        check(task is not None and '\nbsse\n' in deck and deck.index('\nbsse\n') < task.start(), 'bsse comes before task dft energy')
        check('# ecce-run' not in deck, 'no separate monomer decks: NWChem runs them itself')
        check(len(re.findall(r'^\s*bq', deck, re.M)) == 0, 'the geometry has six real atoms, no bq ghosts')
        result, sym = generate(work, extra='ES.Theory.UseSymmetry: 1\nSymmetry: CS\n')
        check(result.returncode == 0 and 'noautosym' in sym and 'counterpoise' in result.stdout,
              'symmetry asked for is off, with a note: the monomers among ghosts have less symmetry')
        result, sym = generate(work, enabled=False, extra='ES.Theory.UseSymmetry: 1\nSymmetry: CS\n')
        check(' autosym' in sym, 'without the tick the same calculation keeps its symmetry')

        result, own = generate(work, extra='ES.Runtype.CounterpoiseOwn: 1\n')
        check(result.returncode == 0 and own == deck, 'the own-basis key changes nothing (NWChem always runs both)')

        result, ionic = generate(work, ids=(7, 42), states=((1, 2), (-1, 2)))
        block = bsse(ionic) or ''
        check(result.returncode == 0 and re.findall(r'^\s*mon\s+(\S+)', block, re.M) == ['frag7', 'frag42'],
              'sparse fragment numbers keep their names (%s)' % result.stderr.strip()[-200:])
        check(re.findall(r'^\s*charge\s+(\S+)', block, re.M) == ['1', '-1']
              and re.findall(r'^\s*mult\s+(\S+)', block, re.M) == ['2', '2'],
              'ionic pair: charges 1/-1, a spin-down fragment keeps multiplicity 2')

        result, plain = generate(work, enabled=False)
        check(result.returncode == 0 and bsse(plain) is None, 'no tick: no bsse block')

        result, _ = generate(work, runtype='Gradient')
        check(result.returncode != 0 and 'for Energy runs' in result.stderr, 'Gradient is refused')
        result, _ = generate(work, states=((1, 2), (0, 1)))
        check(result.returncode != 0 and 'charges add up' in result.stderr, 'a wrong charge sum is refused')
        result, _ = generate(work, category='NWPW', theory='Band Structure')
        check(result.returncode != 0 and 'counterpoise' in result.stderr.lower(), 'plane waves are refused')

        generate(work, enabled=False)
        with (work / 'dimer.param').open('a') as out:
            out.write('ES.Runtype.Counterpoise: 1\n')
        result = subprocess.run([sys.executable, str(PARSERS / 'ai.nwchem'), '-p', '-f', '-b',
                                 '-n', 'dimer', '-t', 'dimer.tpl'], cwd=work,
                                env=dict(os.environ, ECCE_HOME=str(REPO)), capture_output=True, text=True)
        check(result.returncode != 0 and 'at least two fragments' in result.stderr, 'no fragments: refused')

    for name in ('nedruntype.py', 'nedruntype.dlg'):
        text = (CODEREG / name).read_text()
        check(LABEL in text and 'ES.Runtype.Counterpoise' in text and 'Counterpoise Correction' in text,
              '%s offers the Counterpoise correction tick' % name)
        check('CounterpoiseOwn' not in text, '%s has no own-basis tick (NWChem runs both)' % name)

    if failures:
        print('FAIL %d: %s' % (len(failures), '; '.join(failures)))
        return 1
    print('PASS NWChem counterpoise: bsse block, fragments, validation, Runtype Details')
    return 0


if __name__ == '__main__':
    sys.exit(main())
