#!/usr/bin/env python3
"""The hydrogen example of the LAMMPS pack (#1177), without the run: the stored
input is what its script writes, the checker accepts it, and the summary
reads the numbers from the files (hand-written ones here). The stored results
are small, belong together, and are what about.txt says."""
import importlib.util
import re
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
EXAMPLE = HERE.parents[1] / 'packs/LAMMPS/examples/hydrogen-burning'
sys.path[:0] = [str(HERE), str(EXAMPLE)]
import make_example                                   # noqa: E402
from reaxff_test import verify                        # noqa: E402
from systems import Checker                           # noqa: E402


def stored(check):
    """results/ of the hydrogen example against its summary and its text."""
    folder = make_example.RESULTS
    log = (folder / 'lammps.lmpout').read_text()
    said = (folder / 'summary.txt').read_text()
    about = ' '.join((make_example.HERE / 'about.txt').read_text().split())
    check(sum(p.stat().st_size for p in folder.iterdir()) < make_example.LIMIT, 'the results are below 1 MB')
    everything = ''.join(p.read_text() for p in folder.iterdir())
    check(not re.search(r'/(Users|home)/', everything), 'no folder of the computer that ran it')

    again, _ = make_example.summary(folder, log, 5792)
    energies = 'Potential energy'
    lines = [l for l in again.splitlines() if not l.startswith(energies)]
    check(all(l in said.splitlines() for l in lines), 'the summary is of these files', again)
    # The energies kept are a tenth of those the summary was made from.
    whole, kept = [float(re.search(r'for each (-[\d.]+) kcal', t).group(1)) for t in (said, again)]
    check(abs(whole - kept) < 1, 'and the thinned energies give the same heat', (whole, kept))

    frames = (folder / 'lammps.lammpstrj').read_text().split('ITEM: TIMESTEP\n')[1:]
    steps = [int(f.split(None, 1)[0]) for f in frames]
    found = make_example.species(folder / 'lammps.species')
    check(len(frames) <= 101 and steps[0] == 0 and steps[-1] == found[-1][0] == 1000000 and
          all(len(f.splitlines()) == 128 for f in frames), 'whole frames, from the first to the last')

    rows = re.findall(r'(?m)^ +(\d+) +(\d+) +(\d+) +(\d+) +(\d+)$', (make_example.HERE / 'about.txt').read_text())
    wrong = []
    for row in rows:
        ps, h2, o2, water, others = map(int, row)
        counts = dict(found)[ps * 10000]
        have = [counts.get(n, 0) for n in ('H2', 'O2', 'H2O')]
        if have + [sum(counts.values()) - sum(have)] != [h2, o2, water, others]:
            wrong.append((row, counts))
    check(len(rows) == 9 and not wrong, 'about.txt: the table of molecules', wrong)
    small = max(counts.get(n, 0) for _, counts in found for n in ('HO', 'HO2', 'H2O2', 'H', 'O'))
    oxygen = sum('O' in counts for _, counts in found)
    check(small == 4 and oxygen == 2 and 'only 2 of the 101 samples' in about, 'about.txt: the small curves')
    box, made, each = re.search(r': -(\d+) kcal/mol for the box; H2O in the last tenth: ([\d.]+); .* -(\d+) kJ', said).groups()
    check('%s x 4.184 = %.0f kJ/mol' % (box, int(box) * 4.184) in about and
          '/ %s = %s kJ/mol' % (made, each) in about, 'about.txt: the energy', (box, made, each))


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

        log = 'Step PotEng\n0 1\n100 2\n1000 3\nLoop time\nUsing LAMMPS path: /Users/x/bin/lmp\n'
        check(make_example.thinLog(log, 1000) == 'Step PotEng\n0 1\n1000 3\nLoop time\nUsing LAMMPS path: lmp\n',
              'thinning a log')
        text, kept, had = make_example.thinFrames(''.join('ITEM: TIMESTEP\n%d\n' % i for i in range(301)))
        check((kept, had) == (101, 301) and text.endswith('\n300\n'), 'thinning a trajectory', (kept, had))
    stored(check)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
