#!/usr/bin/env python3
"""#704: density of states by element and site label, from pw.x and projwfc.x 6.7.

The outputs are those of whole job scripts: MgO (tetrahedra) and antiferromagnetic
bcc Fe with the labels Fe1 and Fe2 (both spins, Gaussian width 0.2 eV)."""
import importlib.machinery
import importlib.util
import random
import sys
import tempfile
from pathlib import Path

from qe_bands_test import PARSERS, QE, check, failures, numbers, properties


def corner_shares_hold():
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(PARSERS))
    loader = importlib.machinery.SourceFileLoader('qe_bands', str(PARSERS / 'qe.bands'))
    qe = importlib.util.module_from_spec(importlib.util.spec_from_loader('qe_bands', loader))
    loader.exec_module(qe)
    random.seed(704)
    worst = [0.0, 0.0]
    for _ in range(200):
        c = sorted(random.random() for _ in range(4))
        # The share of the energy itself is the integral of e dN, by parts e N - integral of N.
        steps = 4000
        e = c[0] + random.random() * (c[3] - c[0])
        h = (e - c[0]) / steps
        area = sum(qe.below(c, c[0] + (i + 0.5) * h) for i in range(steps)) * h
        shares = qe.corner_shares(c, e)
        worst[0] = max(worst[0], abs(sum(shares) - qe.below(c, e)))
        worst[1] = max(worst[1], abs(sum(x * y for x, y in zip(shares, c)) - (e * qe.below(c, e) - area)))
    check(worst[0] < 1e-9 and worst[1] < 1e-6, 'tetrahedra: corner shares sum up and are exact for a linear quantity', worst)


def main():
    corner_shares_hold()
    m = properties(QE / 'pdos' / 'mgo.pwout')
    total, part = numbers(m, 'DOS'), numbers(m, 'DOSELEMENT')
    check(total and len(part) == len(total) and part[0::3] == total[0::3], 'MgO: three columns on the energies of the total')
    check({'VALENCETOP', 'CONDUCTIONBOTTOM', 'TE'} <= set(m) and 'DOSALPHA' not in m, 'MgO: gap and energy as without projections')
    over = max(a + b - t for t, a, b in zip(total[1::3], part[1::3], part[2::3]))
    check(over < 2e-3, 'MgO: the elements never exceed the total', over)
    top = numbers(m, 'VALENCETOP')[0]
    filled = [sum(part[i + c] * 0.05 for i in range(0, len(part), 3) if top - 7 < part[i] < top + 0.1) for c in (1, 2)]
    print('  electrons in the O 2p band, on Mg and O:', filled)
    check(5.5 < sum(filled) < 6.001 and filled[1] > 5 * filled[0], 'MgO: the valence band holds 6 electrons, most on O', filled)

    text = (QE / 'pdos' / 'mgo.pwout').read_text()
    with tempfile.TemporaryDirectory() as name:
        where = Path(name) / 'x.pwout'
        cut = text.index('ECCE projections up Mg')
        # projwfc.x failed: the job script writes only the end line.
        where.write_text(text[:cut] + 'ECCE projections end\n')
        n = properties(where)
        check(numbers(n, 'DOS') == total and 'DOSELEMENT' not in n, 'no projections: the total alone')
        lines = text[cut:].splitlines(True)
        where.write_text(text[:cut] + ''.join(lines[:3] + lines[4:]))
        n = properties(where)
        check(numbers(n, 'DOS') == total and 'DOSELEMENT' not in n, 'incomplete projections: the total alone')
        where.write_text(text[:cut].replace('ECCE projected density', 'ECCE density'))
        check(numbers(properties(where), 'DOS') == total, 'the total is that of a run without projections')

    f = properties(QE / 'pdos' / 'fe.pwout')
    both, up, dw = (numbers(f, k) for k in ('DOSELEMENT', 'DOSELEMENTALPHA', 'DOSELEMENTBETA'))
    check(up and len(both) == len(up) == len(dw) == len(numbers(f, 'DOS')), 'Fe: Fe1 and Fe2 for both spins')
    ref = [[float(v) for v in l.split()] for l in (QE / 'pdos' / 'fe_gauss.pdos').read_text().splitlines()[1:]]
    worst, count = [0.0] * 4, 0
    for i in range(0, len(up), 3):
        near = min(ref, key=lambda r: abs(r[0] - up[i]))
        if abs(near[0] - up[i]) < 0.03 and 8 < up[i] < 20:
            count += 1
            j = ref.index(near)
            other = ref[j + (1 if up[i] > near[0] else -1)]
            t = (up[i] - near[0]) / (other[0] - near[0])
            here = [a + t * (b - a) for a, b in zip(near, other)][1:]
            for q, mine in enumerate((up[i + 1], dw[i + 1], up[i + 2], dw[i + 2])):
                worst[q] = max(worst[q], abs(mine - here[q]))
    print('  worst difference to projwfc.x (states/eV):', worst, 'at', count, 'energies; largest value', max(up[1::3]))
    check(count > 200 and max(worst) < 0.03, 'Fe: both labels and spins against projwfc.x', worst)
    fermi = numbers(f, 'EFERMI')[0]
    moment = [sum((up[i + c] - dw[i + c]) * 0.05 for i in range(0, len(up), 3) if up[i] < fermi) for c in (1, 2)]
    print('  spin up minus spin down below the Fermi level, Fe1 and Fe2:', moment)
    check(moment[0] > 0.5 and abs(moment[0] + moment[1]) < 0.1, 'Fe: opposite moments on Fe1 and Fe2', moment)
    print('FAILED' if failures else 'PASSED')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
