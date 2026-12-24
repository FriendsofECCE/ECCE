#!/usr/bin/env python3
"""Thermal conductivity (#1484): both analyses with made-up data of known answer,
the input and its refusals, and with lmp a short run of liquid argon each way."""
import json
import math
import random
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from metals_test import choice, crystal                      # noqa: E402
from reaxff_test import job                                  # noqa: E402
from systems import PARSERS, Checker, deck                   # noqa: E402
sys.path.insert(0, str(PARSERS))
import md_heat                                               # noqa: E402

check = Checker()
MD, MDANALYSIS = 'Molecular Dynamics', sys.argv[1] if len(sys.argv) > 1 else shutil.which('mdanalysis')


def table(kappa, noise=0.0, rows=101, length=7.0, area=9.0, flux=8.0, reverse=1.0):
    """Rows of a cell in which KAPPA W/(m K) carries FLUX kJ/mol/ps/nm^2 each way."""
    q = random.Random(4)
    slope = flux * 1e3 / 6.02214076e23 / 1e-30 / 1e9 / kappa            # K/nm
    out = []
    for n in range(rows):
        t = 10.0 * n
        layers = [90 + slope * length * (min(k, 20 - k) - 5) / 20 * reverse + q.gauss(0, noise) for k in range(20)]
        out.append([t, 2 * flux * area * t, area * length, length] + (layers if n else [0.0] * 20))
    return out


def analysis(top):
    r = md_heat.analyse(table(3.0))
    check(abs(r.value / 3.0 - 1) < 1e-9 and r.error < 1e-9 and not r.warnings, 'a gradient of known slope', (r.value, r.warnings))
    r = md_heat.analyse(table(3.0, noise=5.0))
    check(abs(r.value - 3.0) < 4 * r.error and 0.001 < r.error < 0.3, 'noise gives an error, %.3f' % r.error, r.value)
    r = md_heat.analyse(table(0.2, flux=40.0))
    check(any('exchange less often' in w for w in r.warnings), 'a gradient too large is said', r.warnings)
    for rows, word in ((table(3.0, rows=9), 'longer'), (table(3.0, reverse=-1.0), 'no temperature gradient')):
        try:
            md_heat.analyse(rows)
            check(False, 'refused: ' + word)
        except ValueError as exc:
            check(word in str(exc), 'refused: ' + word, exc)
    if not MDANALYSIS:
        return print('SKIP the fluctuations: no mdanalysis')
    # Exponentially correlated fluxes: the integral is sigma^2 tau (as trapezoids of the sampled exponential).
    q, tau, dt, sigma, volume, temperature = random.Random(8), 0.2, 0.02, 3.0, 50.0, 90.0
    keep, j, lines = math.exp(-dt / tau), [0.0] * 3, []
    for n in range(60000):
        j = [keep * x + sigma * math.sqrt(1 - keep * keep) * q.gauss(0, 1) for x in j]
        lines.append('%.10g %g %g %.9g %.9g %.9g' % (n * dt, volume, temperature, *j))
    (top / 'flux').write_text('\n'.join(lines) + '\n')
    integral = sigma ** 2 * dt * (1 + keep) / (1 - keep) / 2 * 1e-12
    want = integral * (1e6 / 6.02214076e23) ** 2 / (1.380649e-23 * volume * 1e-27 * temperature ** 2)
    out = subprocess.run([MDANALYSIS, '--thermal', str(top / 'flux')], capture_output=True, text=True)
    said = {line.split()[0]: line.split()[1:] for line in out.stdout.splitlines()}
    value, error = (float(x) for x in said.get('green-kubo', (0, 0)))
    check(abs(value - want) < 3 * error and error < 0.1 * want, 'fluctuations of known integral: %.4f, exact %.4f, error %.4f' % (value, want, error), out.stderr)
    (top / 'short').write_text('\n'.join(lines[:60]) + '\n')
    out = subprocess.run([MDANALYSIS, '--thermal', str(top / 'short')], capture_output=True, text=True)
    check('too short' in out.stdout + out.stderr and 'pressure' not in out.stdout + out.stderr, 'too short a run is said', out.stderr)


def fluid(times):
    """Liquid argon at its triple point, off the lattice so that it melts."""
    atoms, cell = crystal(['Ar'], 'fcc', 5.7193, times)
    q = random.Random(5)
    return [(s, [x + q.gauss(0, 0.8) for x in r]) for s, r in atoms], cell


LIQUID = dict(theory='LJ', LJParameters='Ar 0.2381 3.405', Charges='none', Cutoff=8.5, Temperature=86.5, TimeStep=5, Ensemble='NVE',
              StageMinimise=1, StageEquilibrate=1, EquilibrationEnsemble='NVT', EquilibrationSteps=2000, FrameEvery=100000)


def decks(top):
    copper = crystal(['Cu'], 'fcc', 3.615, 3)
    silicon = crystal(['Si'], 'dia', 5.43, 2)
    eam = dict(theory='EAM', Potential=choice('Cu_mishin1.eam.alloy'), Ensemble='NVT', Steps=20000)
    n = 0

    def ask(system, **settings):
        nonlocal n
        n += 1
        return deck(top / ('d%d' % n), *system, MD, **settings)
    text, err = ask(copper, Heat='fluctuations', HeatFluxEvery=10, **eam)
    check(text and 'compute ecce_stress all stress/atom NULL virial' in text and 'print 10 "ecce-heatflux' in text and 'electrons' in text,
          'a metal: the flux, and that the electrons are missing', err)
    text, err = ask(silicon, theory='Tersoff', Potential=choice('Si.tersoff'), Ensemble='NVT', Steps=20000, Heat='gradient')
    check(text and text.index('fix ecce_profile') < text.index('fix ecce_exchange') < text.index('fix ecce_heat all print') < text.index('\nrun '),
          'three-body potential: the gradient', err)
    text, err = ask(copper, **eam)
    check(text and 'ecce_h' not in text, 'nothing without the setting', err)
    tersoff = dict(theory='Tersoff', Potential=choice('Si.tersoff'), Ensemble='NVT', Steps=20000)
    salt = crystal(['Na', 'Cl'], 'nacl', 5.64, 2) if 'nacl' in __import__('metals_test').SITES else None
    for system, settings, word in ((silicon, dict(tersoff, Heat='fluctuations'), 'three and more atoms'),
                                   (copper, dict(eam, Ensemble='NPT', Heat='gradient'), 'NVE or NVT'),
                                   (copper, dict(eam, Elastic=1, Heat='gradient', Steps=39000), 'switch off the elastic'),
                                   (copper, dict(eam, Steps=900, Heat='gradient'), '100 exchanges')) + (
                                  ((salt, dict(LIQUID, LJParameters='Na 0.1 2.6; Cl 0.1 4.4', Charges='Na 1; Cl -1', Steps=20000,
                                               Heat='fluctuations'), 'long-range charges'),) if salt else ()):
        text, err = ask(system, **settings)
        check(text is None and word in err, 'refused: ' + word, err)


def runs(top):
    """Short: only the order of size, 0.13 W/(m K)."""
    for way, more in (('fluctuations', dict(Steps=20000)), ('gradient', dict(Steps=30000, HeatExchangeEvery=40))):
        text, err = deck(top / way, *fluid(4), MD, **dict(LIQUID, Heat=way, **more))
        rc, log = job(top / (way + 'run'), text or '')
        said = subprocess.run([sys.executable, str(PARSERS / 'lammps_heat.py'), str(top / (way + 'run') / 'lammps.lmpout')], capture_output=True, text=True)
        if not check(rc == 0 and said.returncode == 0, way + ': runs and is read', err or said.stderr or log[-600:]):
            continue
        if way == 'gradient':
            value = json.loads(said.stdout)['value']
            kept = next((top / 'gradientrun').rglob('ecce-parse-heat.txt'))
            shown = subprocess.run([sys.executable, str(PARSERS / 'lammps.heat')], input=kept.read_text(), capture_output=True, text=True).stdout
            check('MDKAPPA' in shown and shown.count('key: ') == 2, 'MD Summary gets value and error', shown)
        elif MDANALYSIS:
            (top / 'got').write_text(said.stdout.split('fluxes\n', 1)[1])
            out = subprocess.run([MDANALYSIS, '--thermal', str(top / 'got')], capture_output=True, text=True).stdout
            value = next((float(x.split()[1]) for x in out.splitlines() if x.startswith('green-kubo')), 0)
        else:
            continue
        check(0.07 < value < 0.22, '%s: %.3f W/(m K)' % (way, value))


with tempfile.TemporaryDirectory() as tmp:
    analysis(Path(tmp))
    decks(Path(tmp))
    if shutil.which('lmp'):
        runs(Path(tmp))
    else:
        print('SKIP the runs: no lmp')
sys.exit(check.finish())
