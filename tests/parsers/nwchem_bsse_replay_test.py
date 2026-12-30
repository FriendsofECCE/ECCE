#!/usr/bin/env python3
"""An NWChem counterpoise run shows the complex's results (#178).

During bsse NWChem nests its ecce_print labels one level deeper for every
step after the complex ("task_energy task_energy ... dft%begin%..."), and the
only task-level block left is the last monomer's.  Replayed through
nwchem.desc, the calculation must get the complex's total energy, orbitals,
charges, dipole and energy parts, and nothing from the later steps.  The
fixture is the ecce.out trace of a real NWChem 7.2.3 water-dimer
B3LYP/def2-SVP run, cut to the complex and the last monomer step.
"""
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from eccejobmonitor_sim import read_desc, replay, run_parser, parse_parser_output  # noqa: E402

REPO = HERE.parent.parent
PARSERS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')
FIXTURE = REPO / 'tests/data/nwchem_water_dimer_bsse.eprint'
ARGS = ['.', 'Energy', 'DFT', 'RDFT', '0']
# Whole-run times are printed once, at the deepest level, and are the run's own.
RUN_WIDE = ('all tasks cpu time', 'all tasks wall time')
failures = []


def check(ok, what):
    print('  %s %s' % ('ok  ' if ok else 'FAIL', what), flush=True)
    if not ok:
        failures.append(what)


def delivered(result):
    """The block each parse type ends with: the one the calculation keeps."""
    last = {}
    for block in result.blocks:
        if block.delivered:
            last[block.entry.type] = block
    return last


def values(entry, block, key):
    out, err, rc = run_parser(str(PARSERS), entry, block, ARGS)
    for rec in parse_parser_output(out):
        if rec['key'] == key:
            return rec['flat'].get('values', '').split()
    return []


def main():
    desc = read_desc(str(PARSERS / 'nwchem.desc'))
    result = replay(desc, str(FIXTURE))
    check(result.runaway is None, 'no block left open (%s)' % (result.runaway,))

    nested = [b for b in result.blocks if b.delivered
              and b.text.startswith('task_energy task_energy')
              and not any(k in b.text.split('\n', 1)[0] for k in RUN_WIDE)]
    check(not nested, 'no block from a step after the complex is delivered (%s)'
          % sorted({b.entry.type for b in nested}))

    last = delivered(result)
    te = last.get('TEPROP')
    check(te is not None, 'the calculation gets a total energy')
    if te is not None:
        got = values(te.entry, te, 'TE')
        check(got and abs(float(got[0]) - -152.727614113821) < 1e-9,
              'total energy -152.727614113821 Hartree, the complex (%s)' % got)

    for kind, key, first in (('MULLIKEN', 'MULLIKEN', -0.165158852845245),
                             ('DIPOLE][MP2DIPOLE', None, None),
                             ('COULOMB', None, None),
                             ('NNREPUL', None, None),
                             ('MO', None, None)):
        block = last.get(kind)
        check(block is not None and block.text.startswith('task_energy dft%'),
              '%s comes from the complex (%s)' % (kind, block.text.split('\n', 1)[0] if block else None))
        if block is not None and key and first is not None:
            got = values(block.entry, block, key)
            check(got and abs(float(got[0]) - first) < 1e-9,
                  '%s first value %.6f (%s)' % (key, first, got[:1]))

    if failures:
        print('FAILED: %d' % len(failures))
        return 1
    print('PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
