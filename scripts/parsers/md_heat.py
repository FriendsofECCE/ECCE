#!/usr/bin/env python3
"""Thermal conductivity of a molecular dynamics run, for any code: the settings,
and the analysis of a run with a temperature gradient made by exchanging
velocities (Mueller-Plathe 1997).  The one from the fluctuations of the heat
flux (Green-Kubo) is mdanalysis --thermal."""
from collections import namedtuple

LAYERS = 20                     # along the gradient; heat goes from the middle one to the first
SKIP = 0.3                      # of the run, left for the gradient to form
BLOCKS = 5
FLUX, PROFILE = b'ecce-heatflux', b'ecce-heatprofile'      # start a row in the output
WAYS = (b'no', b'fluctuations', b'gradient')

Heat = namedtuple('Heat', 'way every')
Result = namedtuple('Result', 'value error start end position temperature fitted difference mean flux warnings')


def read(ai, prefix, box, steps, stage, other):
    """The settings, or None.  OTHER: what else the production is to do to the cell."""
    way = ai.choice(prefix + 'Heat', b'no', WAYS)
    if way == b'no':
        return None
    what = b'the thermal conductivity'
    if not box:
        ai.error(what + b' needs a periodic cell; add one in the Periodic Builder')
    if other:
        ai.error(what + b' needs a cell left alone; switch off ' + other)
    if stage.ensemble not in (b'NVE', b'NVT') or stage.start != stage.end:
        ai.error(what + b' needs NVE or NVT at one temperature for the production; let the cell find its size in an '
                 b'equilibration with NPT before it')
    if way == b'fluctuations':
        every = ai.count(prefix + 'HeatFluxEvery', b'5', b'the interval between heat fluxes')
        if steps // every < 100:
            ai.error(b'the fluctuations need 100 heat fluxes at the very least, and a good value 100 000 or more; '
                     b'make the production longer')
        return Heat(way, every)
    every = ai.count(prefix + 'HeatExchangeEvery', b'100', b'the interval between exchanges')
    if steps // every < 100:
        ai.error(b'the temperature gradient needs 100 exchanges at the very least; make the production longer')
    if every % 10 and steps // (10 * every) < 30:
        ai.error(b'use a multiple of 10 for the steps between exchanges, or make the production longer')
    return Heat(way, every)


def slope(x, y):
    n = len(x)
    mx, my = sum(x) / n, sum(y) / n
    return sum((a - mx) * (b - my) for a, b in zip(x, y)) / sum((a - mx) ** 2 for a in x)


def gradients(profile, length):
    """Of the two halves, away from the layers that exchange: rising, then falling."""
    half, width = len(profile) // 2, length / len(profile)
    side = range(2, half - 1)
    x = [k * width for k in side]
    return slope(x, [profile[k] for k in side]), -slope(x, [profile[half + k] for k in side])


def analyse(rows, reduced=False):
    """ROWS: time (ps), heat moved so far (kJ/mol), volume (nm^3), length (nm) and the
    temperatures of the layers (K).  W/(m K)."""
    if len(rows) < 2 * BLOCKS + 5:
        raise ValueError('the run stopped before its temperature profile was written often enough; make it longer')
    skip = int(SKIP * len(rows))
    rows = rows[skip:]
    part = (len(rows) - 1) // BLOCKS
    rows = rows[-(part * BLOCKS + 1):]
    # kJ/mol/ps/nm^2 over K/nm in W/(m K)
    unit = 1.0 if reduced else 1e3 / 6.02214076e23 / 1e-12 / 1e-18 / 1e9

    def one(some):
        """Row 0 only gives the heat at the start; its temperatures are older."""
        first, last, n = some[0], some[-1], len(some) - 1
        length = last[3]
        mean = [sum(r[k] for r in some[1:]) / n for k in range(4, len(last))]
        flux = (last[1] - first[1]) / (last[0] - first[0]) / (2 * last[2] / length)
        up, down = gradients(mean, length)
        return flux, mean, length, up, down
    flux, mean, length, up, down = one(rows)
    if not flux > 0:
        raise ValueError('no heat was exchanged in this run')
    if not up + down > 0:
        raise ValueError('the exchange made no temperature gradient that can be told from the noise; '
                         'exchange more often or make the run longer')
    value = unit * flux / ((up + down) / 2)
    parts = [one(rows[k * part:(k + 1) * part + 1]) for k in range(BLOCKS)]
    # A block's gradient may be zero; its spread is what matters.
    g = [(p[3] + p[4]) / 2 / p[0] for p in parts]
    middle = sum(g) / BLOCKS
    spread = (sum((x - middle) ** 2 for x in g) / (BLOCKS - 1) / BLOCKS) ** 0.5
    error = value * spread / abs(middle) if middle else abs(value)
    half, width = len(mean) // 2, length / len(mean)
    overall = sum(mean) / len(mean)
    difference = mean[half] - mean[0]
    fitted = [None] * len(mean)
    for start, s in ((0, up), (half, -down)):
        side = [start + k for k in range(2, half - 1)]
        x0, y0 = sum(side) / len(side), sum(mean[k] for k in side) / len(side)
        for k in range(start, start + half):
            fitted[k] = y0 + s * (k - x0) * width
    warnings = []
    if error > 0.2 * value:
        warnings.append('the run is short: the error is %.0f %% of the value; it halves when the run is four times longer' % (100 * error / value))
    drift = g[0] + g[1] - g[3] - g[4]
    if abs(drift) / 2 > max(0.1 * middle, 2.5 * spread):
        warnings.append('the gradient still changes during the run, so the flow is not steady yet; make the run longer')
    if abs(up - down) > max(0.2 * (up + down), 4 * spread * flux):
        warnings.append('the gradients of the two halves of the cell differ by %.0f %%; make the run longer' % (200 * abs(up - down) / (up + down)))
    if difference > 0.25 * overall:
        warnings.append('the temperature differs by %.0f %% of its mean along the cell, which is too much for one value; '
                        'exchange less often' % (100 * difference / overall))
    return Result(value, error, rows[0][0], rows[-1][0], [(k + 0.5) * width for k in range(len(mean))], mean, fitted,
                  difference, overall, flux, warnings)
