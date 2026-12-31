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
             category='DFT', theory='RDFT', charge=0, extra='', explicit=False):
    cp.writeFiles(str(work), 'dimer', 'nwchem', counterpoise=enabled)
    if explicit:
        # Without the library names std2NWChem writes the shells themselves.
        gbs = work / 'dimer.gbs'
        gbs.write_text(re.sub(r'NameBasis\n.*?EndNameBasis\n', '', gbs.read_text(), flags=re.S))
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


def shells(deck, tag):
    """[(shell, rows)] of one tag in the ao basis block."""
    block = re.search(r'^basis "ao basis".*?\n(.*?)^END', deck, re.M | re.S | re.I).group(1)
    out, cur = [], None
    for line in block.splitlines():
        head = re.match(r'^\s*(\S+)\s+([SPDFGL]|SP)\s*$', line, re.I)
        if head:
            cur = [head.group(2), []] if head.group(1) == tag else None
            if cur:
                out.append(cur)
        elif cur is not None:
            cur[1].append(line.split())
    return out


def ghostUnit():
    """atom_basis.ghostBasis on a block with ECP, fitting and per-atom tags."""
    sys.path.insert(0, str(PARSERS))
    try:
        from atom_basis import ghostBasis
    except ImportError:
        check(False, 'atom_basis.ghostBasis exists')
        return
    text = (b'basis "ao basis" spherical print\n  O4 library O "def2-svp"\n'
            b'  I library "def2-svp"\n  bqH library H "6-31g"\n  H library "6-31g"\nEND\n'
            b'basis "cd basis" print\nO    S\n    1.0    1.0\nEND\n'
            b'ECP\n  I library "def2-ecp"\nEND\n')
    out = ghostBasis(text).decode()
    ao = out.split('basis "cd basis"')[0]
    check(re.search(r'^\s*bqO4\s+library\s+O\s+"def2-svp"$', ao, re.M) is not None,
          'per-atom tag O4 gets bqO4 library O')
    check(re.search(r'^\s*bqI\s+library\s+I\s+"def2-svp"$', ao, re.M) is not None,
          'an ECP element gets its ghost basis')
    check(len(re.findall(r'^\s*bqH\s', ao, re.M)) == 1, 'an existing bqH entry is not doubled')
    cd = out.split('basis "cd basis"')[1].split('ECP')[0]
    check(re.search(r'^bqO\s+S\n\s+1\.0\s+1\.0$', cd, re.M) is not None, 'fitting-basis shells are copied too')
    check('bq' not in out.split('ECP\n')[1], 'no ECP for ghosts: they have no core electrons')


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
        check(len(re.findall(r'^\s*bq', deck.split('geometry', 1)[1].split('\nend\n', 1)[0], re.M)) == 0, 'the geometry has six real atoms, no bq ghosts')
        result, sym = generate(work, extra='ES.Theory.UseSymmetry: 1\nSymmetry: CS\n')
        check(result.returncode == 0 and 'noautosym' in sym and 'counterpoise' in result.stdout,
              'symmetry asked for is off, with a note: the monomers among ghosts have less symmetry')
        result, sym = generate(work, enabled=False, extra='ES.Theory.UseSymmetry: 1\nSymmetry: CS\n')
        check(' autosym' in sym, 'without the tick the same calculation keeps its symmetry')

        # NWChem stops at the first ghost step ("gridrtunc: no basis on ghost
        # atom?") unless every element has a bq<El> entry.
        for el in ('H', 'O'):
            check(re.search(r'^\s*bq%s\s+library\s+%s\s+"def2-svp"\s*$' % (el, el), deck, re.M) is not None,
                  'library basis: ghost entry bq%s library %s' % (el, el))
        result, expl = generate(work, explicit=True)
        check(result.returncode == 0 and 'library' not in expl.split('basis "ao basis"')[1].split('END')[0],
              'explicit basis: shells written, no library names')
        for el in ('H', 'O'):
            real, ghost = shells(expl, el), shells(expl, 'bq' + el)
            check(real and real == ghost, 'explicit basis: bq%s carries the same %d shells as %s'
                  % (el, len(real), el))
        result, plain = generate(work, enabled=False)
        check(' bq' not in plain, 'no tick: no ghost basis entries')
        ghostUnit()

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
