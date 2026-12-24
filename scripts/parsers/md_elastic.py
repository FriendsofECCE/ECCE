"""Elastic constants of a crystal, for every MD code ECCE writes.

The cell is strained a little, both ways, in the six directions; the change of
the stress is a column of the 6x6 matrix.  A code's ai.* writes the strained
cells in its own language and its reader gives rows of (state, volume in nm^3,
energy in kJ/mol, pressures xx yy zz yz xz xy in bar).  State 0 is the cell
as it is, 2d+1 and 2d+2 are +strain and -strain in direction d of NAMES.
A shear strain is the tangent of the angle (engineering strain)."""
import math
from collections import namedtuple

NAMES = ('xx', 'yy', 'zz', 'yz', 'xz', 'xy')
STATES = 13
ROW = b'ecce-elastic'           # starts a row in the output
SKIP = 0.2                      # of each strained cell's run, left for it to settle
GPA = 1e-4                      # of a bar
ENERGY = 1.66053907e-3          # GPa per kJ/mol/nm^3
Elastic = namedtuple('Elastic', 'strain')
Result = namedtuple('Result', 'matrix error stress moduli moduli_error poisson anisotropy lowest cubic energy warnings')


def read(ai, prefix, hot, ensemble, box):
    """The settings, or None.  HOT: at a temperature, otherwise after a minimisation."""
    if not ai.flag(prefix + 'Elastic'):
        return None
    if not box:
        ai.error(b'elastic constants need a periodic cell; add one in the Periodic Builder')
    if hot and ensemble != b'NVT':
        ai.error(b'elastic constants need NVT as the ensemble of the production (each strained cell is kept at its size and '
                 b'temperature); let the cell find its size in an equilibration with NPT before it')
    strain = ai.positive(prefix + ('ElasticStrainHot' if hot else 'ElasticStrain'), b'1.0' if hot else b'0.1', b'the strain')
    if strain > 5:
        ai.error(b'elastic constants are for small strains; use at most 5 %')
    return Elastic(strain / 100)


def gradients(strain):
    """(state, F) of each strained cell: every vector r of it becomes F r.  F is
    upper triangular, which keeps a along x and b in the xy plane."""
    for d in range(6):
        for k, e in enumerate((strain, -strain)):
            f = [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0]]
            i, j = ((0, 0), (1, 1), (2, 2), (1, 2), (0, 2), (0, 1))[d]
            f[i][j] += e
            yield 2 * d + 1 + k, f


def inverse(m):
    n = len(m)
    a = [list(r) + [float(i == j) for j in range(n)] for i, r in enumerate(m)]
    for c in range(n):
        p = max(range(c, n), key=lambda r: abs(a[r][c]))
        if abs(a[p][c]) < 1e-12:
            return None
        a[c], a[p] = a[p], a[c]
        a[c] = [x / a[c][c] for x in a[c]]
        for r in range(n):
            if r != c:
                a[r] = [x - a[r][c] * y for x, y in zip(a[r], a[c])]
    return [r[n:] for r in a]


def lowest(m):
    """The smallest eigenvalue of a symmetric matrix (Jacobi)."""
    a, n = [list(r) for r in m], len(m)
    for _ in range(100 * n):
        off, p, q = max((abs(a[i][j]), i, j) for i in range(n) for j in range(i + 1, n))
        if off < 1e-10:
            break
        t = 0.5 * math.atan2(2 * a[p][q], a[q][q] - a[p][p])
        c, s = math.cos(t), math.sin(t)
        for k in range(n):
            a[k][p], a[k][q] = c * a[k][p] - s * a[k][q], s * a[k][p] + c * a[k][q]
        for k in range(n):
            a[p][k], a[q][k] = c * a[p][k] - s * a[q][k], s * a[p][k] + c * a[q][k]
    return min(a[i][i] for i in range(n))


def moduli(c):
    """Bulk and shear modulus of a polycrystal by Voigt, Reuss and Hill, and
    Young's modulus by the same; None if the matrix has no inverse."""
    s = inverse(c)
    if s is None:
        return None
    bv = (c[0][0] + c[1][1] + c[2][2] + 2 * (c[0][1] + c[0][2] + c[1][2])) / 9
    gv = (c[0][0] + c[1][1] + c[2][2] - c[0][1] - c[0][2] - c[1][2] + 3 * (c[3][3] + c[4][4] + c[5][5])) / 15
    br = s[0][0] + s[1][1] + s[2][2] + 2 * (s[0][1] + s[0][2] + s[1][2])
    gr = 4 * (s[0][0] + s[1][1] + s[2][2] - s[0][1] - s[0][2] - s[1][2]) + 3 * (s[3][3] + s[4][4] + s[5][5])
    if not br or not gr:
        return None
    b, g = [bv, 1 / br], [gv, 15 / gr]
    b.append(sum(b) / 2)
    g.append(sum(g) / 2)
    return b, g, [9 * x * y / (3 * x + y) if 3 * x + y else 0.0 for x, y in zip(b, g)]


def mean(rows):
    """Mean of the columns and its error from five blocks; a single row has no error."""
    keep = rows[int(SKIP * len(rows)):] if len(rows) > 1 else rows
    n = len(keep)
    middle = [sum(r[k] for r in keep) / n for k in range(len(keep[0]))]
    if n < 10:
        return middle, None
    blocks = [keep[n * b // 5:n * (b + 1) // 5] for b in range(5)]
    parts = [[sum(r[k] for r in b) / len(b) for k in range(len(middle))] for b in blocks]
    return middle, [math.sqrt(sum((p[k] - middle[k]) ** 2 for p in parts) / 20) for k in range(len(middle))]


def analyse(rows, strain, hot):
    """Result of ROWS (state, volume, energy, six pressures); ValueError in words for the user."""
    states = {}
    for r in rows:
        states.setdefault(r[0], []).append(r[1:])
    if any(n not in states for n in range(STATES)):
        raise ValueError('the run has %d of the %d strained cells: it stopped too early' % (len(set(states) - {0}), STATES - 1))
    means = {n: mean(states[n]) for n in range(STATES)}
    noisy = all(e is not None for _, e in means.values())
    warnings = []
    raw, spread = [[0.0] * 6 for _ in range(6)], [[0.0] * 6 for _ in range(6)]
    for d in range(6):
        (up, eu), (down, ed) = means[2 * d + 1], means[2 * d + 2]
        for i in range(6):
            raw[i][d] = -(up[2 + i] - down[2 + i]) * GPA / (2 * strain)
            if noisy:
                spread[i][d] = math.hypot(eu[2 + i], ed[2 + i]) * GPA / (2 * strain)
    c = [[(raw[i][j] + raw[j][i]) / 2 for j in range(6)] for i in range(6)]
    # The two halves are measured apart, so their difference is an error too.
    error = [[max(math.hypot(spread[i][j], spread[j][i]) / 2, abs(raw[i][j] - raw[j][i]) / 2) if i != j else spread[i][i]
              for j in range(6)] for i in range(6)] if noisy else None
    stress = [-p * GPA for p in means[0][0][2:]]
    volume, zero = means[0][0][0], means[0][0][1]
    # At 0 K the curvature of the energy gives the diagonal a second time.
    energy = None if hot else [(means[2 * d + 1][0][1] + means[2 * d + 2][0][1] - 2 * zero) / volume / strain ** 2 * ENERGY for d in range(6)]
    top = max(abs(x) for r in c for x in r)
    if not top:
        raise ValueError('the stress does not change with the strain')
    made = moduli(c)
    small = lowest(c)
    off = max(abs(raw[i][j] - raw[j][i]) for i in range(6) for j in range(6))
    if small <= 0:
        warnings.append('The crystal is not stable: a strain exists that lowers its energy (the smallest eigenvalue of the matrix is %.3g GPa).' % small)
    if max(abs(s) for s in stress) > 0.005 * top:
        warnings.append('The cell is not at rest: it has a stress of %.3g GPa before any strain. Let it find its size first (%s), or the constants are those of a crystal under pressure.' % (
            max(stress, key=abs), 'an equilibration with NPT, long enough' if hot else 'relax the cell in the minimisation'))
    if off > 0.03 * top and not noisy:
        warnings.append('The matrix is not symmetric within 3 % of its largest element: use a smaller strain, or a smaller force tolerance.')
    if energy and any(abs(a - c[d][d]) > 0.03 * top for d, a in enumerate(energy)):
        warnings.append('The energies give other constants than the stresses: use a tighter force tolerance, or a larger strain.')
    if hot and not noisy:
        warnings.append('The run is too short for an error: it needs at least 13 rows of averages for each of the 13 cells.')
    moduli_error = None
    if made and noisy:
        total = [[0.0] * 3 for _ in range(3)]
        for i in range(6):
            for j in range(i, 6):
                step = [list(r) for r in c]
                step[i][j] += error[i][j]
                step[j][i] = step[i][j]
                other = moduli(step)
                for k in range(3):
                    for n in range(3):
                        total[k][n] += (other[k][n] - made[k][n]) ** 2 if other else 0
        moduli_error = [[math.sqrt(x) for x in r] for r in total]
        if moduli_error[1][2] > 0.1 * abs(made[1][2]):
            warnings.append('The error of the shear modulus is more than a tenth of it: use more steps, more atoms or a larger strain.')
    cubic = None
    groups = [(0, 0), (1, 1), (2, 2)], [(0, 1), (0, 2), (1, 2)], [(3, 3), (4, 4), (5, 5)]
    values = [sum(c[i][j] for i, j in g) / 3 for g in groups]
    rest = [(i, j) for i in range(6) for j in range(i, 6) if all((i, j) not in g for g in groups)]
    room = [[max(0.01 * top, 3 * error[i][j] if noisy else 0) for j in range(6)] for i in range(6)]
    if all(abs(c[i][j] - v) < room[i][j] for g, v in zip(groups, values) for i, j in g) and all(abs(c[i][j]) < room[i][j] for i, j in rest):
        cubic = [(v, math.sqrt(sum(error[i][j] ** 2 for i, j in g)) / 3 if noisy else None) for g, v in zip(groups, values)]
    poisson = (3 * made[0][2] - 2 * made[1][2]) / (6 * made[0][2] + 2 * made[1][2]) if made else None
    zener = 2 * cubic[2][0] / (cubic[0][0] - cubic[1][0]) if cubic and cubic[0][0] != cubic[1][0] else None
    if not made:
        warnings.append('The matrix has no inverse, so there are no moduli.')
    return Result(c, error, stress, made, moduli_error, poisson, zener, small, cubic, energy, warnings)
