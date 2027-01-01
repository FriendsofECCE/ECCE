#!/usr/bin/env python3
"""The recommended k-point grid and cutoff (#349): the rule itself, and what
ai.qe and ai.eccepw write for Automatic and for numbers given by hand."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

PARSERS = Path(__file__).resolve().parents[2] / 'scripts' / 'parsers'
sys.path.insert(0, str(PARSERS))
from pw_grid import recommend  # noqa: E402
import qe_check  # noqa: E402
from qe_check import suggestedCutoff  # noqa: E402
from qe_sssp import CUTOFFS  # noqa: E402

failed = 0


def check(what, got, want):
    global failed
    if got != want:
        failed += 1
        print('FAIL  %s: %r, not %r' % (what, got, want))


def cubic(a):
    return [[a, 0, 0], [0, a, 0], [0, 0, a]]


def hexagonal(a, c):
    return [[a, 0, 0], [-a / 2, a * 3 ** .5 / 2, 0], [0, 0, c]]


SI = [[0, 2.715, 2.715], [2.715, 0, 2.715], [2.715, 2.715, 0]]
SI2 = [('Si', 0, 0, 0), ('Si', 1.3575, 1.3575, 1.3575)]
WATER = [('O', 9.9, 0, 0), ('H', .86, 0, 0), ('H', 9.7, .9, 0)]
CUBE = [('Si', x + d, y + d, z + d) for d in (0, 1.3575)
        for x, y, z in ((0, 0, 0), (0, 2.715, 2.715), (2.715, 0, 2.715), (2.715, 2.715, 0))]
CARBON = [('C', 0, 0, 0), ('C', 0, 1.42, 0)]


def grid(cell, atoms, metal=False):
    return recommend(cell, [a[1:] for a in atoms], metal)[0]


check('cubic 5', grid(cubic(5.0), [('X', 0, 0, 0), ('X', 2.5, 2.5, 2.5)]), [4, 4, 4])
check('cubic 4.99999', grid(cubic(4.99999), [('X', 0, 0, 0), ('X', 2.5, 2.5, 2.5)]), [4, 4, 4])
check('the same, a metal', grid(cubic(5.0), [('X', 0, 0, 0), ('X', 2.5, 2.5, 2.5)], True), [8, 8, 8])
check('silicon, two atoms', grid(SI, SI2), [7, 7, 7])
check('silicon, the cube of eight', grid(cubic(5.43), [('Si', x, x, x) for x in (0, 1.3575, 2.715, 4.0725)]), [4, 4, 4])
check('graphite', grid(hexagonal(2.46, 6.7), CARBON + [('C', 0, 0, 3.35), ('C', 1.23, .71, 3.35)]), [10, 10, 3])
check('graphene, a slab', grid(hexagonal(2.46, 15), CARBON, True), [17, 17, 1])
check('water in a box, across the edge', grid(cubic(10), WATER), [1, 1, 1])
check('a large crystal', grid(cubic(26), [('X', 2.0 * i, 2.0 * i, 2.0 * i) for i in range(13)]), [1, 1, 1])
check('the slab says why', 'empty space along c' in recommend(hexagonal(2.46, 15), [a[1:] for a in CARBON], True)[1], True)
# The stated spacing is the one the grid keeps: 2 pi / 36 and 2 pi / 20 per Å.
check('a metal says 0.17', 'at most 0.17 per' in recommend(hexagonal(2.46, 15), [a[1:] for a in CARBON], True)[1], True)
check('an insulator says 0.31', 'at most 0.31 per' in recommend(hexagonal(2.46, 6.7), [a[1:] for a in CARBON], False)[1], True)
try:
    recommend([[1, 0, 0], [2, 0, 0], [0, 0, 1]], [[0, 0, 0]], False)
    check('a flat cell', 'accepted', 'refused')
except ValueError:
    pass

HEADERS = {
    'Si.pbe-n-rrkjus.UPF': '<PP_HEADER wfc_cutoff="  4.374E+001" rho_cutoff="1.749E+002"/>',
    'O.pbe-paw.UPF': '    Suggested minimum cutoff for wavefunctions:  47. Ry\n'
                     '    Suggested minimum cutoff for charge density: 423. Ry\n',
    'Al.pbe-n-rrkjus.UPF': '<PP_HEADER z_valence="3.0" wfc_cutoff="29." rho_cutoff="143."/>',
    'C.us.pbe.UPF': '   30.0  240.0  Suggested cutoff for wfc and rho\n',
    'H_ONCV_PBE.upf': '<PP_HEADER z_valence="1.0"/>',
}


def run(generator, cell, atoms, settings, folder):
    for name, text in HEADERS.items():
        (folder / name).write_text(text)
    (folder / 'x.frag').write_text(
        'fragment\ntitle: x\nlattice_vectors:\n' + ''.join('%.8f %.8f %.8f\n' % tuple(v) for v in cell) +
        'num_atoms: %d\natom_info: symbol cart\natom_list:\n' % len(atoms) +
        ''.join('%s %.8f %.8f %.8f\n' % a for a in atoms))
    (folder / 'x.param').write_text('Theory: PW\nRunType: Energy\ntitle: x\nES.Theory.PW.PseudoDir: .\n' +
                                    ''.join('ES.Theory.%s: %s\n' % kv for kv in settings.items()))
    template = 'qe.tpl' if generator == 'ai.qe' else 'eccepw.tpl'
    (folder / 'deck.tpl').write_bytes((PARSERS / template).read_bytes())
    p = subprocess.run([sys.executable, str(PARSERS / generator), '-p', '-f', '-n', 'x', '-t', 'deck.tpl'],
                       cwd=str(folder), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    err = p.stderr.decode('utf-8')
    if p.returncode:
        return '', err
    made = [f for f in folder.iterdir() if f.name.startswith('x.') and f.suffix not in ('.frag', '.param')]
    return (made[0] if made else folder / 'deck.tpl').read_text(), err


def points(deck):
    m = re.search(r'K_POINTS (\w+)(?:\n\s*([\d ]+))?', deck) or re.search(r'^(kpoints) (.*)$', deck, re.M)
    return None if not m else 'gamma' if m.group(1) == 'gamma' else m.group(2).strip()


def cutoffs(deck):
    return re.findall(r'ecut(?:wfc|rho) = (\S+)', deck)


AUTO = {'PW.KPointScheme': 'Automatic (from the cell)', 'PW.RecommendedCutoff': 1, 'PW.EcutWfc': '30.0'}
with tempfile.TemporaryDirectory() as t:
    def qe(what, cell, atoms, settings, k, cut):
        folder = Path(t) / re.sub(r'\W', '_', what)
        folder.mkdir()
        deck, err = run('ai.qe', cell, atoms, settings, folder)
        check(what + ', k-points', points(deck), k)
        check(what + ', cutoffs', cutoffs(deck), cut)
        return err

    f = Path(t)
    err = qe('silicon', SI, SI2, AUTO, '7 7 7 0 0 0', ['44', '352'])
    check('the hints', re.findall(r'ai\.qe hint \[(.*?)\]: (Recommended.*)', err),
          [('cutoff', 'Recommended: 44 Ry (Si)'), ('kpoints', 'Recommended: 7 x 7 x 7')])
    check('the numbers of the hints', re.findall(r'ai\.qe hint \[(\w+-value)\]: (.*)', err),
          [('cutoff-value', '44'), ('kpoints-value', '7 7 7')])
    #  Automatic never gets a warning from Verify about the grid, the cutoff or the
    #  occupations, and follows a cell that is changed; typed numbers do not.
    layers = [('Al', 0, 0, 0), ('Al', 1.43, 1.43, 2.02), ('Al', 0, 0, 4.05)]
    smear = dict(AUTO, **{'PW.Occupations': 'Smearing (metal)', 'PW.Degauss': '0.02'})
    fcc = lambda a: [[0, a / 2, a / 2], [a / 2, 0, a / 2], [a / 2, a / 2, 0]]
    for what, cell, atoms, settings, k in (
            ('new silicon', SI, SI2, AUTO, '7 7 7 0 0 0'),
            ('new aluminium', fcc(4.05), [('Al', 0, 0, 0)], smear, '16 16 16 0 0 0'),
            ('new aluminium, larger cell', fcc(8.1), [('Al', x, y, z) for x, y, z in (
                (0, 0, 0), (0, 2.025, 2.025), (2.025, 0, 2.025), (2.025, 2.025, 0), (4.05, 2.025, 2.025),
                (2.025, 4.05, 2.025), (2.025, 2.025, 4.05), (4.05, 4.05, 4.05))], smear, '8 8 8 0 0 0'),
            ('new aluminium slab', [[2.86, 0, 0], [0, 2.86, 0], [0, 0, 16]], layers, smear, '13 13 1 0 0 0'),
            ('new water', cubic(10), WATER, AUTO, 'gamma'),
            ('new silicon, larger cell', cubic(5.43), CUBE, AUTO, '4 4 4 0 0 0'),
            ('typed, larger cell', cubic(5.43), CUBE, {'PW.KPointScheme': 'Monkhorst-Pack grid', 'PW.KPointsNk1': 7,
             'PW.KPointsNk2': 7, 'PW.KPointsNk3': 7, 'PW.EcutWfc': '30.0'}, '7 7 7 0 0 0')):
        folder = Path(t) / re.sub(r'\W', '_', what)
        folder.mkdir()
        deck, err = run('ai.qe', cell, atoms, settings, folder)
        check(what, points(deck), k)
        qe_check.DECK = str(folder / 'x.pwin')
        found = []
        qe_check.check([line.rstrip('\r') for line in deck.split('\n')], {},
                       lambda level, n, topic, text: found.append((level, topic, text)))
        check(what + ', Verify looked', any(f[1] == 'k-points' for f in found), True)
        check(what + ', no warning', [f for f in found if f[0] != 'GOOD'], [])
    qe('a metal', SI, SI2, dict(AUTO, **{'PW.Occupations': 'Smearing (metal)'}), '12 12 12 0 0 0', ['44', '352'])
    qe('graphene', hexagonal(2.46, 15), CARBON, AUTO, '10 10 1 0 0 0', ['30', '240'])
    err = qe('water', cubic(10), WATER, AUTO, 'gamma', ['47', '423'])
    check('H suggests nothing', 'note [ecutwfc]: the pseudopotential file of H ' in err, True)
    qe('typed in the dialog', SI, SI2, {'PW.KPointScheme': 'Monkhorst-Pack grid', 'PW.KPointsNk1': 2, 'PW.KPointsNk2': 3,
       'PW.KPointsNk3': 4, 'PW.KPointsSk1': 1, 'PW.EcutWfc': '20.0', 'PW.RecommendedCutoff': 0}, '2 3 4 1 0 0', ['20.0', '160'])
    qe('numbers from a script', SI, SI2, dict(AUTO, **{'PW.KPointsNk1': 6, 'PW.KPointsNk2': 6, 'PW.KPointsNk3': 6,
       'PW.EcutWfc': '60.0'}), '6 6 6 0 0 0', ['60.0', '480'])
    qe('an older calculation', SI, SI2, {'PW.KPointScheme': 'Monkhorst-Pack grid', 'PW.KPointsNk1': 4, 'PW.KPointsNk2': 4,
       'PW.KPointsNk3': 4, 'PW.EcutWfc': '30.0'}, '4 4 4 0 0 0', ['30.0', '240'])
    qe('Gamma chosen', SI, SI2, dict(AUTO, **{'PW.KPointScheme': 'Gamma point only'}), 'gamma', ['44', '352'])
    check('the density cutoff', [suggestedCutoff(str(f / 'silicon' / n), 'rho') for n in sorted(HEADERS)],
          [143.0, 240.0, None, 423.0, 174.9])

    # A file of the SSSP library goes by its tested cutoff, whatever its head says.
    sssp = f / 'sssp'
    sssp.mkdir()
    for name in ('Si.pbe-n-rrkjus_psl.1.0.0.UPF', 'Cu.paw.z_11.ld1.psl.v1.0.0-low.upf'):
        (sssp / name).write_text(HEADERS['Si.pbe-n-rrkjus.UPF'])
    check('SSSP', [suggestedCutoff(str(p), k) for p in sorted(sssp.iterdir()) for k in ('wfc', 'rho')], [90.0, 720.0, 30.0, 240.0])
    check('SSSP, no such file', suggestedCutoff(str(sssp / 'H.pbe-rrkjus_psl.1.0.0.UPF')), None)
    check('SSSP, every element', (len(CUTOFFS), min(r / w for w, r in CUTOFFS.values()) >= 4), (103, True))

    for what, settings, want in (('auto', AUTO, '7 7 7'), ('hand', dict(AUTO, **{'PW.KPointsNk1': 6}), '6 4 4'),
                                 ('unset', {}, '4 4 4')):
        folder = f / ('pw-' + what)
        folder.mkdir()
        deck, err = run('ai.eccepw', SI, SI2, settings, folder)
        check('ECCE-PW ' + what, points(deck), want)
        check('ECCE-PW hints ' + what, len(re.findall(r'^ai\.eccepw hint \[', err, re.M)), 4)

print('%d failed' % failed if failed else 'pw_grid: ok')
sys.exit(bool(failed))
