#!/usr/bin/env python3
"""The hydrogen example of the LAMMPS pack (#1177), without the run: the stored
input is what its script writes, the checker accepts it, and the summary
reads the numbers from the files (hand-written ones here)."""
import importlib.util
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
EXAMPLE = HERE.parents[1] / 'packs/LAMMPS/examples/hydrogen-burning'
sys.path[:0] = [str(HERE), str(EXAMPLE)]
import make_example                                   # noqa: E402
from reaxff_test import verify                        # noqa: E402
from systems import Checker                           # noqa: E402


def main():
    check = Checker()
    with tempfile.TemporaryDirectory() as top:
        top = Path(top)
        text = make_example.makeInput(top / 'deck')
        check(text == make_example.INPUT.read_text(), 'the stored input is what the script writes')
        check('\ntimestep 0.1\n' in text and '\nrun 1000000\n' in text, '100 ps in steps of 0.1 fs')
        out = verify(top, text, 120)
        check('BAD' not in out and 'UNSURE' not in out, 'the checker accepts it', out)

        head = '#  Timestep    No_Moles    No_Specs    '
        good = head + 'H2    O2\n0\t60\t2\t40\t20\n' + head + 'H2    O2    H2O    HO\n10000\t60\t4\t37\t18\t2\t2\n'
        (top / 'lammps.species').write_text(good)
        report, water = make_example.summary(top, 'LAMMPS (test)\n', 1)
        check(water and 'First H2O in the sample at 1 ps' in report and '37 H2, 18 O2' in report, 'the summary', report)
        (top / 'lammps.species').write_text(good.split(head)[1].join([head, '']))
        report, water = make_example.summary(top, '', 1)
        check(not water and 'No H2O' in report, 'a run without water is not an example', report)
        (top / 'lammps.species').write_text(good.replace('\t37\t', '\t36\t'))
        try:
            make_example.summary(top, '', 1)
            lost = ''
        except SystemExit as exc:
            lost = str(exc)
        check('do not add up' in lost, 'lost atoms are noticed', lost)

        path = make_example.HERE.parent / 'copper-expansion/make_example.py'
        spec = importlib.util.spec_from_file_location('copper_example', str(path))
        copper = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(copper)
        text = copper.makeInput(top / 'copper', 300)
        check(text == copper.INPUT.read_text(), 'copper: the stored input is what the script writes')
        out = verify(top, text, 500)
        check('BAD' not in out and 'UNSURE' not in out, 'copper: the checker accepts it', out)
        report = copper.summary([(300, (3.6, 300, 0)), (1300, (3.672, 1300, 0))])
        check('1300 K: 20.0 x 10^-6' in report, 'copper: the expansion', report)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
