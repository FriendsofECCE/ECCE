#!/usr/bin/env python3
"""Starting guess from fragments (#252): the ORCA and Gaussian 16 inputs of a
Cu(II) dimer model and an O2 pair against stored ones, sums that do not match,
and inputs that must not change. --update rewrites the stored inputs.
Also: a Gaussian 16 counterpoise input leaves NBO out and says so (#1574)."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
EXPECTED = HERE / 'expected/fragment-guess'
PARSERS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or HERE.parents[1] / 'scripts/parsers')
TEMPLATE = {code: (HERE.parents[1] / 'scripts/parsers' / name).read_text()
            for code, name in (('orca', 'orca.tpl'), ('gauss16', 'g16.tpl'))}
BASIS = {'orca': 'useRouteCard def2-SVP\n', 'gauss16': 'useRouteCard def2SVP N\n'}
XC = {'orca': 'B3LYP', 'gauss16': 'B3LYP (hybrid)'}

CU = ([('Cu', 0, 0, 0), ('Cl', 2.2, 0, 0), ('Cl', -2.2, 0, 0),
       ('Cu', 0, 0, 3.4), ('Cl', 2.2, 0, 3.4), ('Cl', -2.2, 0, 3.4)], [1, 1, 1, 2, 2, 2])
O2 = ([('O', 0, 0, 0), ('O', 1.21, 0, 0), ('O', 0, 0, 3.2), ('O', 1.21, 0, 3.2)], [1, 1, 2, 2])
WATER_DIMER = ([('O', -1.55, 0.0, 0.0), ('H', -1.93, 0.76, -0.45), ('H', -1.93, -0.76, -0.45),
                ('O', 1.35, 0.0, 0.0), ('H', 0.40, 0.0, 0.0), ('H', 1.68, 0.0, 0.90)], [1, 1, 1, 2, 2, 2])


def generate(code, system, states, charge, mult, tick=True, extra=''):
    atoms, tags = system
    param = ('Category: DFT\nTheory: UDFT\nRunType: Energy\nES.Theory.DFT.XCFunctionals: %s\n'
             'Charge: %d\nChemSys.Multiplicity: %d\n' % (XC[code], charge, mult)) + extra
    if tick:
        param += 'ES.Theory.SCF.FragmentGuess: 1\n'
    frag = '# frag\nnum_atoms: %d\ntitle: pair\n' % len(atoms)
    if states:
        frag += 'fragment_states: %d\n' % len(states)
        frag += ''.join('%d %d %d\n' % (n, q, m) for n, (q, m) in enumerate(states, 1))
        frag += 'atom_fragment_list:\n' + ''.join('%d\n' % t for t in tags)
    frag += 'atom_info: symbol cart\natom_list:\n' + ''.join('%s %g %g %g\n' % a for a in atoms)
    with tempfile.TemporaryDirectory(prefix='fragguess-') as tmp:
        work = Path(tmp)
        for name, text in (('x.param', param), ('x.frag', frag), ('x.basis', BASIS[code]),
                           ('deck', TEMPLATE[code])):
            (work / name).write_text(text)
        done = subprocess.run([sys.executable, str(PARSERS / ('ai.' + code)), '-p', '-f', '-b', '-n', 'x', '-t', 'deck'],
                              cwd=tmp, env=dict(os.environ, ECCE_HOME=str(HERE.parents[1])), capture_output=True, text=True)
        assert done.returncode == 0, done.stderr
        return (work / 'deck').read_text(), done.stderr


def main():
    failed = []

    def check(ok, what):
        print(('ok   ' if ok else 'FAIL ') + what)
        if not ok:
            failed.append(what)

    cases = {
        'cu-dimer-singlet': (CU, [(0, 2), (0, -2)], 0, 1),
        'cu-dimer-triplet': (CU, [(0, 2), (0, 2)], 0, 3),
        'o2-pair-singlet': (O2, [(0, 3), (0, -3)], 0, 1),
        'o2-pair-quintet': (O2, [(0, 3), (0, 3)], 0, 5),
    }
    for code in ('orca', 'gauss16'):
        for name, case in cases.items():
            deck, err = generate(code, *case)
            stored = EXPECTED / (name + '.' + code)
            if '--update' in sys.argv:
                stored.parent.mkdir(exist_ok=True)
                stored.write_text(deck)
            check(deck == stored.read_text(), '%s %s: the stored input' % (code, name))
            check(not err, '%s %s: no warning (%s)' % (code, name, err.strip()))

        plain, _ = generate(code, CU, [(0, 2), (0, -2)], 0, 1, tick=False)
        for what, system, states, extra in (
                ('no fragments', CU, None, ''),
                ('counterpoise off, orbitals read', CU, [(0, 2), (0, -2)], 'ES.Theory.SCF.OrbitalGuessFile: start.gbw\n')):
            deck, err = generate(code, system, states, 0, 1, extra=extra)
            reference = generate(code, system, None, 0, 1, tick=False, extra=extra)[0]
            check(deck == reference, '%s %s: input unchanged' % (code, what))
            # DeckWriter shows only this form in Verify.
            check(err.startswith('ai.%s note [' % code) and ']: ' in err and 'left out' in err,
                  '%s %s: says so' % (code, what))
        check(plain == generate(code, CU, None, 0, 1, tick=False)[0], code + ' not ticked: input unchanged')

        deck, err = generate(code, CU, [(1, 1), (0, -2)], 0, 1)
        check('charges add up to 1' in err and 'multiplicity 2' in err, code + ' sums that differ are named')
        deck, err = generate(code, CU, [(0, 2), (0, 2)], 0, 1)
        check('multiplicity 3' in err, code + ' two spins up in a singlet are named')
        # A net spin down is the same state with every spin turned over.
        a = generate(code, CU, [(1, 1), (0, -2)], 1, 2)
        b = generate(code, CU, [(1, 1), (0, 2)], 1, 2)
        check(a == b and not a[1], code + ' a net spin down is turned over')

    # Gaussian stops in l607 when it runs NBO on the ghost-atom fragments (#1574).
    cp = 'ES.Runtype.Counterpoise: 1\n'
    nbo = 'UseNBO: 1\nNBOVersion: Built-in (NBO 3.1)\n'
    deck, err = generate('gauss16', WATER_DIMER, [(0, 1), (0, 1)], 0, 1, tick=False, extra=cp + nbo)
    route = deck.split('\n\n')[0]
    check('Counterpoise=2' in route and 'NBO' not in route and 'Pop=(full)' in route,
          'gauss16 counterpoise: NBO is left out of the route')
    check(err.startswith('ai.gauss16 note [Counterpoise=]: ') and 'NBO' in err and err.count('\n') == 1,
          'gauss16 counterpoise: one note says NBO is left out (%s)' % err.strip())
    deck, err = generate('gauss16', WATER_DIMER, [(0, 1), (0, 1)], 0, 1, tick=False, extra=cp)
    check('Counterpoise=2' in deck and not err, 'gauss16 counterpoise without NBO: no note')
    deck, err = generate('gauss16', WATER_DIMER, [(0, 1), (0, 1)], 0, 1, tick=False, extra=nbo)
    check('Pop=(NBO,full)' in deck and not err, 'gauss16 NBO without counterpoise: kept')

    scan = generate('orca', CU, [(0, 2), (0, -2)], 0, 1, extra='ES.Theory.SCF.BrokenSymmetryGuess: 1\n')[0]
    check('GuessMix' not in scan, 'orca: the fragments replace the HOMO/LUMO mix')
    print('%d failed' % len(failed))
    return bool(failed)


if __name__ == '__main__':
    sys.exit(main())
