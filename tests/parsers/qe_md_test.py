#!/usr/bin/env python3
"""#153: FRAMETIME of a pw.x molecular dynamics run (si_md: 8 Si in the fixture, Berendsen)."""
import sys

from qe_bands_test import QE, check, failures, properties


def main():
    path = QE / 'spin' / 'si_md20.pwout'      # pw.x 6.7, 8 Si, 20 steps of 1 fs
    text = path.read_text()
    found = properties(path, runtype='Dynamics')
    times = [float(v[0][0]) for v in found.get('FRAMETIME', [])]
    frames = text.count('\nATOMIC_POSITIONS')
    # The replay delivers no GEOMTRACE block for md; the real monitor gives 19 frames (not verified here).
    check(len(times) == frames == 20, 'one time per ATOMIC_POSITIONS block', (len(times), frames))
    check(len(found['TEMPVEC']) == 20, '20 temperatures', len(found['TEMPVEC']))
    check(all(abs(t - 0.001 * (i + 1)) < 1e-9 for i, t in enumerate(times)), 'frame k is at k fs', times[:3])
    check(all(u == 'ps' for _, _, u in found['FRAMETIME']), 'in ps')
    # Temperature k belongs to the state before frame k: the first is the starting temperature.
    check(float(found['TEMPVEC'][0][0][0]) == 300.0 or abs(float(found['TEMPVEC'][0][0][0]) - 300) < 1e-6,
          'the first temperature is that of the start', found['TEMPVEC'][0][0])
    check('FRAMETIME' not in properties(QE / 'h2o_relax.pwout'), 'a geometry optimisation has no FRAMETIME')
    print('FAILED' if failures else 'PASSED')
    return 1 if failures else 0


sys.exit(main())
