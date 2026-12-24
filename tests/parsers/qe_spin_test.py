#!/usr/bin/env python3
"""#153: bands and density of states of a spin-polarised run (bcc Fe, pw.x 6.7), against pw.x and dos.x."""
import sys
import tempfile
from pathlib import Path

import qe_bands_test as base
from qe_bands_test import QE, check, failures, numbers, properties


def main():
    scf = (QE / 'spin' / 'fe_scf.pwout').read_text()
    with tempfile.TemporaryDirectory() as name:
        where = Path(name) / 'fe.pwout'
        where.write_text(scf + 'ECCE band structure: G 1 H 7 N 13 moment 0\n' + (QE / 'spin' / 'fe_bands.pwout').read_text())
        b = properties(where)
        up, dw = numbers(b, 'BANDS'), numbers(b, 'BANDSBETA')
        check(len(up) == len(dw) == 13 * 14, 'Fe: both spins have 13 k-points x 14 bands', (len(up), len(dw)))
        check(len(numbers(b, 'BANDPATH')) == 13 * 4, 'Fe: one path for both spins')
        check(max(abs(x - y) for x, y in zip(up, dw)) > 0.5, 'Fe: the spins differ (exchange splitting)')
        check(numbers(b, 'EFERMI') == [17.3372], 'Fe: Fermi level of the SCF', numbers(b, 'EFERMI'))
        check('BANDFILL' not in b and 'BANDFILLBETA' not in b, 'Fe: a metal has no filled bands')
        # The first level of each spin, as pw.x prints it after 'SPIN UP' / 'SPIN DOWN'.
        text = (QE / 'spin' / 'fe_bands.pwout').read_text().splitlines()
        for tag, got in (('SPIN UP', up), ('SPIN DOWN', dw)):
            at = next(i for i, l in enumerate(text) if tag in l)
            line = next(l for l in text[at:] if 'bands (ev)' in l)
            level = float(text[text.index(line, at) + 2].split()[0])
            check(abs(got[0] - level) < 1e-4, 'Fe: first level of ' + tag.lower() + ' as printed', (got[0], level))

        where.write_text(scf + 'ECCE density of states: 8 8 8 0.2 moment 0\n' + (QE / 'spin' / 'fe_nscf.pwout').read_text())
        d = properties(where)
        tot, ua, da = (numbers(d, k) for k in ('DOS', 'DOSALPHA', 'DOSBETA'))
        check(tot and len(tot) == len(ua) == len(da), 'Fe: DOS, DOSALPHA and DOSBETA', (len(tot), len(ua), len(da)))
        check(max(abs(t - u - v) for t, u, v in zip(tot[1::3], ua[1::3], da[1::3])) < 2e-6, 'Fe: DOS is the sum of the spins')
        # dos.x: columns E, dos up, dos down, integral (Gaussian width 0.2 eV).
        ref = [[float(v) for v in l.split()] for l in (QE / 'spin' / 'fe_gauss.dos').read_text().splitlines()[1:]]
        by = {round(r[0], 3): r for r in ref}
        energy = tot[0::3]
        worst = [0.0, 0.0]
        n = 0
        for i, e in enumerate(energy):
            if -3 < e - 17.4588 < 3:    # dos.x's energies are on its own grid: interpolate between neighbours
                j = min(range(len(ref)), key=lambda q: abs(ref[q][0] - e))
                n += 1
                worst[0] = max(worst[0], abs(ua[3 * i + 1] - ref[j][1]))
                worst[1] = max(worst[1], abs(da[3 * i + 1] - ref[j][2]))
        print('  worst difference to dos.x (states/eV), up and down:', worst, 'at', n, 'energies')
        check(n > 50 and worst[0] < 0.05 and worst[1] < 0.05, 'Fe: both spins against dos.x', worst)
        check(numbers(d, 'EFERMI') == [17.3372], 'Fe: Fermi level of the SCF')

        # fixed occupations: a moment of 2 means 9 filled bands up and 7 down for 16 electrons
        out = (QE / 'spin' / 'fe_bands.pwout').read_text().replace('Marzari-Vanderbilt smearing, width (Ry)=  0.0100', '')
        where.write_text(scf + 'ECCE band structure: G 1 H 7 N 13 moment 2\n' + out)
        f = properties(where)
        check(numbers(f, 'BANDFILL') == [9] and numbers(f, 'BANDFILLBETA') == [7], 'moment 2: 9 filled up, 7 down',
              (numbers(f, 'BANDFILL'), numbers(f, 'BANDFILLBETA')))
        check(len(numbers(f, 'BANDPATH')) == 13 * 4 and 'moment' not in ' '.join(f['BANDPATH'][-1][1]), 'moment: not read as a corner')
    print('FAILED' if failures else 'PASSED')
    return 1 if failures else 0


sys.exit(main())
