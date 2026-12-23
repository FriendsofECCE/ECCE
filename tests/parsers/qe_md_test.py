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
    check(len(found['GEOMTRACE']) == 20, 'the 20 frames of the trace are all delivered', len(found['GEOMTRACE']))
    check(len(times) == frames == 20, 'one time per ATOMIC_POSITIONS block', (len(times), frames))
    check(len(found['TEMPVEC']) == 20, '20 temperatures', len(found['TEMPVEC']))
    check(all(abs(t - 0.001 * (i + 1)) < 1e-9 for i, t in enumerate(times)), 'frame k is at k fs', times[:3])
    check(all(u == 'ps' for _, _, u in found['FRAMETIME']), 'in ps')
    # Temperature k belongs to the state before frame k: the first is the starting temperature.
    check(float(found['TEMPVEC'][0][0][0]) == 300.0 or abs(float(found['TEMPVEC'][0][0][0]) - 300) < 1e-6,
          'the first temperature is that of the start', found['TEMPVEC'][0][0])
    # Times and frames must stay equal in number (FrameTimes.H drops all times otherwise).
    lines = text.splitlines(keepends=True)
    starts = [i for i, l in enumerate(lines) if 'Entering Dynamics' in l]
    cuts = {'1 step': starts[1], '2 steps': starts[2],
            'stopped after a time line': starts[5] + 2,     # up to the "time =" line, no positions yet
            'stopped inside the positions': starts[5] + 9}  # the block of the frame is incomplete
    for label, cut in cuts.items():
        part = QE / 'spin' / 'md_cut.pwout'
        part.write_text(''.join(lines[:cut]))
        try:
            got = properties(part, runtype='Dynamics')
        finally:
            part.unlink()
        n = (len(got.get('FRAMETIME', [])), len(got.get('GEOMTRACE', [])))
        check(n[0] == n[1], 'times == frames, ' + label, n)
    check('FRAMETIME' not in properties(QE / 'h2o_relax.pwout'), 'a geometry optimisation has no FRAMETIME')
    print('FAILED' if failures else 'PASSED')
    return 1 if failures else 0


sys.exit(main())
