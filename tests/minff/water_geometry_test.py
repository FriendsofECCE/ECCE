#!/usr/bin/env python3
"""Every rigid water of the bundled force fields has the geometry of its own
model (#1497): H-H of [ settles ] against the published bond and angle, and
against the flexible form in the same file.  Verify warns of the OPC water
min.ff had before."""
import math
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PARSERS = REPO / 'scripts/parsers'
sys.path.insert(0, str(PARSERS))
# O-H (nm) and H-O-H (degrees) of the papers.
SPC, TIP, OPC, OPC3 = (0.1, 109.47), (0.09572, 104.52), (0.08724, 103.6), (0.09789, 109.47)
MODELS = {'spc': SPC, 'spce': SPC, 'opc': OPC, 'opc3': OPC3, 'tip3p-fb': (0.101181082494, 108.14844252)}
bad = 0


def check(ok, what, more=''):
    global bad
    bad += not ok
    print(('ok    ' if ok else 'FAIL  ') + what + ('' if ok else ': ' + more))


def section(text, name):
    body = re.search(r'^\[ *%s *\](.*?)(?=^\[|\Z)' % name, text, re.M | re.S)
    return [w for w in (line.split(';')[0].split() for line in body.group(1).splitlines())
            if w and not w[0].startswith('#')] if body else []


files = [p for d in ('third_party/minff/min.ff', 'third_party/python/atomipy/ffparams/min.ff', 'third_party/clayff/clayff.ff')
         for p in sorted((REPO / d).glob('*.itp')) if re.search(r'^\[ *settles *\]', p.read_text(errors='replace'), re.M)]
check(len(files) >= 27, 'the rigid waters are found', str(len(files)))
for path in files:
    text = path.read_text(errors='replace')
    oh, hh = (float(x) for x in section(text, 'settles')[0][2:4])
    angle = 2 * math.degrees(math.asin(hh / 2 / oh))
    bond, bend = MODELS.get(path.stem, TIP)
    name = '/'.join(path.parts[-3:])
    check(abs(oh - bond) < 1e-5 and abs(angle - bend) < 0.05, name, 'O-H %g nm, %.2f degrees; the model %g, %g' % (oh, angle, bond, bend))
    if section(text, 'bonds') and section(text, 'angles'):
        flexible = float(section(text, 'bonds')[0][3]), float(section(text, 'angles')[0][4])
        check(abs(oh - flexible[0]) < 1e-5 and abs(angle - flexible[1]) < 0.05, name + ' agrees with its flexible form', str(flexible))

import gmx_check                                                                    # noqa: E402


class Gro:
    xyz = [[0, 0, 0]] * 4


GOOD = (REPO / 'third_party/minff/min.ff/opc.itp').read_text(errors='replace')
with tempfile.TemporaryDirectory() as tmp:
    for text, warn in ((GOOD, False), (GOOD.replace('0.08724\t0.13712', '0.08724\t0.142461'), True)):
        top = Path(tmp, 'topol.top')
        top.write_text('[ defaults ]\n1 2 yes 0.5 0.8333\n' + text + '\n[ system ]\nx\n[ molecules ]\nSOL 1\n')
        said = gmx_check.system_checks({'integrator': 'md', 'dt': '0.001'}, gmx_check.Top(str(top), ()), Gro)
        check(any('OPC' in s for s, _ in said) == warn, 'GROMACS Verify %s' % ('warns of the old OPC water' if warn else 'says nothing of the right one'), str(said))
        deck = Path(tmp, 'deck')
        deck.write_text('units real\nquit\n# ecce-data begin\nBond Coeffs # harmonic\n\n1 600.4 0.8724\n\nAngle Coeffs # harmonic\n\n1 75.05 %s\n\n# ecce-data end\n'
                        % ('109.4697' if warn else '103.6032'))
        said = subprocess.run([sys.executable, PARSERS / 'verifyinput', '-f', deck, '-c', 'LAMMPS'], capture_output=True, text=True).stdout
        check(('OPC' in said) == warn, 'LAMMPS Verify, the same', said)
sys.exit(bad > 0)
