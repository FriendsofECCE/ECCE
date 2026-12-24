#!/usr/bin/env python3
"""A Martini system becomes beads in ECCE: the structure from the launch check,
the frames from the job script's awk and gromacs.geomtrace (#1201). No gmx."""
import json
import math
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PARSERS = os.path.join(ROOT, 'scripts', 'parsers')
sys.path.insert(0, PARSERS)
sys.dont_write_bytecode = True
import gmx_beads

failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print(('ok    ' if ok else 'FAIL  ') + what)


def section(text, head, count):
    lines = text.split(head, 1)[1].splitlines()[1:]
    return lines[:count]


with tempfile.TemporaryDirectory(dir=os.getcwd()) as tmp:
    subprocess.run([sys.executable, os.path.join(ROOT, 'packs/MARTINI/parsers/martini_bilayer.py'),
                    '--lipids', 'POPC:16', '--ns', '0.02', '--out', tmp], check=True, stdout=subprocess.DEVNULL)
    top, gro, mdp = [os.path.join(tmp, n) for n in ('topol.top', 'conf.gro', 'production.mdp')]
    made = gmx_beads.structure(top, gro, mdp)
    with open(os.path.join(tmp, 'beads.json')) as f:
        told = json.load(f)
    count = sum(m['count'] * len(m['beads']) for m in told['molecules'])
    kinds = [line.split() for line in section(made, 'bead_types:', len(told['types']))]
    check({k[3]: (float(k[0]), float(k[1]), k[2]) for k in kinds} ==
          {t['name']: (t['radius'], t['mass'], t['color']) for t in told['types']},
          'radius, mass and colour of each type are those of the builder')
    names = [kinds[int(k) - 1][3] for k in section(made, 'bead_list:', count)]
    check(names == [b for m in told['molecules'] for _ in range(m['count']) for b in m['beads']], 'every bead has its type')
    check('length_unit' not in made, 'lengths are in Angstrom')
    at = [[float(x) for x in line.split()[1:]] for line in section(made, 'atom_list:', count)]
    first = [10 * float(x) for x in open(gro).read().splitlines()[2][20:44].split()]
    check(math.dist(at[0], first) < 1e-6, 'nm of the structure became Angstrom')
    bonds = [[int(x) for x in line.split()[:2]] for line in
             section(made, 'num_bonds:', 1 + sum(m['count'] * len(m['bonds']) for m in told['molecules']))[1:]]
    check(len(bonds) == int(re.search(r'num_bonds: (\d+)', made)[1]) == 32 * len(told['molecules'][0]['bonds']) and
          max(math.dist(at[i - 1], at[j - 1]) for i, j in bonds) < 10, 'bonds of the topology, none across the box')

    # Cholesterol: masses of its own on the beads that place the virtual sites;
    # salt: the chloride bead has the mass of the ion.
    mixed = os.path.join(tmp, 'mixed')
    subprocess.run([sys.executable, os.path.join(ROOT, 'packs/MARTINI/parsers/martini_bilayer.py'),
                    '--upper', 'POPC:16,CHOL:8', '--lower', 'POPE:24', '--salt', '0.5',
                    '--out', mixed], check=True, stdout=subprocess.DEVNULL)
    text = gmx_beads.structure(*[os.path.join(mixed, n) for n in ('topol.top', 'conf.gro', 'production.mdp')])
    with open(os.path.join(mixed, 'beads.json')) as f:
        told = json.load(f)
    kinds = [line.split() for line in section(text or 'bead_types:', 'bead_types:', len(told['types']))]
    check(text and {k[3]: (float(k[0]), float(k[1]), k[2]) for k in kinds} ==
          {t['name']: (t['radius'], t['mass'], t['color']) for t in told['types']}, 'cholesterol is of beads too')
    check(text and int(re.search(r'num_bonds: (\d+)', text)[1]) == sum(m['count'] * len(m['bonds']) for m in told['molecules']),
          'its virtual sites are joined to it')

    split = [[1.0, 1, 1], [31.0, 1, 1]]
    gmx_beads.whole(split, [[32, 0, 0], [0, 32, 0], [0, 0, 32]], [(1, 2)])
    check(split[1][0] == -1, 'a molecule broken over a face is put together')

    gmx_beads.mark(mdp, True)
    gmx_beads.mark(mdp, True)
    check(open(mdp).read().count('; ECCE-BEADS') == 1, 'the run input is marked once')
    gmx_beads.mark(mdp, False)
    check('ECCE-BEADS' not in open(mdp).read(), 'and the mark goes with the beads')

    fixture = os.path.join(ROOT, 'tests/gromacs_md/fixtures')
    check(gmx_beads.structure(os.path.join(fixture, 'topol.top'), os.path.join(fixture, 'conf.gro'), mdp) is None,
          'a system of atoms is left alone')

    # The awk of the job script, on two frames as trjconv writes them.
    with open(os.path.join(ROOT, 'scripts/gensub'), encoding='latin-1') as f:
        awk = re.search(r"""-v bead="\$bead"[^']* '(BEGIN.*?)' ecce_traj_new\.pdb""", f.read())[1]
    pdb = ''.join('TITLE     x t= %d.00000 step= 0\nCRYST1   %.3f   32.000  128.000  90.00  90.00  90.00 P 1           1\n' % (t, 32 + t) +
                  'ATOM      1  NC3 POPC    1       4.060  20.310  90.500  1.00  0.00            \n'
                  'ATOM      2  W   W       2       5.000   6.000   7.000  1.00  0.00            \nENDMDL\n' for t in (0, 5))
    for bead, key in (('X', 'BEADTRACE'), ('', 'GEOMTRACE')):
        text = subprocess.run(['awk', '-v', 'nfr=2', '-v', 'bead=' + bead, awk], input=pdb, text=True, stdout=subprocess.PIPE, check=True).stdout
        out = subprocess.run([sys.executable, os.path.join(PARSERS, 'gromacs.geomtrace')], input=text, text=True, stdout=subprocess.PIPE, check=True).stdout
        check(re.findall(r'key: (\w+)', out) == [key, 'LATTICEVEC', 'FRAMETIME'] * 2 and 'sigma' not in out and
              ' 4.060 20.310 90.500' in out and ' 37.000000 0.000000' in out, key + ', box and time of each frame, in Angstrom')
sys.exit(failed > 0)
