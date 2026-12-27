#!/usr/bin/env python3
"""GROMACS's force fields come with ECCE (#1550).

    tests/lammps/shipped_ff_test.py

With no gmx on the PATH, GMXLIB and GMXDATA unset and GROMACS's share folders
hidden, md_forcefield.read_gromacs (what LAMMPS Molecular reads its system
with) still resolves a salt solution in AMBER99SB-ILDN with TIP3P or SPC/E
water from third_party/gromacs-top. Where /usr/share/gromacs/top exists, the
force field read from it must be the same, number for number.
"""
import ast
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from systems import PARSERS, REPO, Checker    # noqa: E402

check = Checker()
SYSTEM = Path('/usr/share/gromacs/top')
SHIPPED = REPO / 'third_party/gromacs-top'

TOP = """#include "amber99sb-ildn.ff/forcefield.itp"
#include "amber99sb-ildn.ff/{water}.itp"
#include "amber99sb-ildn.ff/ions.itp"

[ system ]
salt water

[ molecules ]
SOL 3
NA 1
CL 1
"""

# Run in a copy of the parsers: prints the force field as JSON, and which
# folders library() and gmx_beads.library() found the files in.
DUMP = r"""
import json, sys
import md_forcefield, gmx_beads

def plain(x):
    if isinstance(x, dict):
        return sorted([repr(sorted(k) if isinstance(k, frozenset) else k), plain(v)] for k, v in x.items())
    if isinstance(x, (list, tuple, set, frozenset)):
        items = [plain(v) for v in x]
        return sorted(items, key=repr) if isinstance(x, (set, frozenset)) else items
    if hasattr(x, '__dict__'):
        return plain(vars(x))
    return x

ff = md_forcefield.read_gromacs(sys.argv[1])
print(json.dumps({'ff': plain(ff),
                  'library': [str(d) for d in md_forcefield.library() if (d / 'amber99sb-ildn.ff').is_dir()],
                  'beads': gmx_beads.library('amber99sb-ildn.ff/ions.itp', sys.argv[1])}))
"""


def dump(tools, top, env):
    p = subprocess.run([sys.executable, '-c', DUMP, str(top)], cwd=str(tools), env=env,
                       capture_output=True, text=True)
    if p.returncode:
        return None, p.stderr
    return json.loads(p.stdout), ''


def main():
    if not (SHIPPED / 'amber99sb-ildn.ff/forcefield.itp').is_file():
        check(False, 'third_party/gromacs-top has amber99sb-ildn.ff')
        return check.finish()
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        tools = tmp / 'parsers'
        shutil.copytree(str(PARSERS), str(tools), ignore=shutil.ignore_patterns('__pycache__'))
        for name in ('md_forcefield.py', 'gmx_beads.py'):
            f = tools / name
            text = f.read_text()
            for d in ('/usr/local/gromacs/share/gromacs/top', '/usr/share/gromacs/top'):
                text = text.replace(d, '/nonexistent')
            f.write_text(text)
        (tmp / 'empty').mkdir()
        bare = {k: v for k, v in os.environ.items() if k not in ('GMXLIB', 'GMXDATA', 'ECCE_HOME')}
        bare.update(PATH=str(tmp / 'empty'), ECCE_HOME=str(REPO), PYTHONPATH=str(tools))
        normal = {k: v for k, v in os.environ.items() if k != 'ECCE_HOME'}
        normal['PYTHONPATH'] = str(PARSERS)

        for water in ('tip3p', 'spce'):
            top = tmp / ('%s.top' % water)
            top.write_text(TOP.format(water=water))
            got, err = dump(tools, top, bare)
            if not check(got is not None, '%s: read without GROMACS' % water, err):
                continue
            check(got['library'] == [str(SHIPPED)], '%s: found in ECCE\'s copy only' % water, got['library'])
            check(got['beads'] == str(SHIPPED / 'amber99sb-ildn.ff/ions.itp'),
                  '%s: gmx_beads finds ECCE\'s ions.itp' % water, got['beads'])
            ff = dict((ast.literal_eval(k), v) for k, v in got['ff'])
            names = [ast.literal_eval(k) for k, _ in ff['molecules']]
            check({'CL', 'NA', 'SOL'} <= set(names),
                  '%s: water and both ions' % water, names)
            if not (SYSTEM / 'amber99sb-ildn.ff/forcefield.itp').is_file():
                print('skip  %s: no %s to compare with' % (water, SYSTEM))
                continue
            ref, err = dump(PARSERS, top, normal)
            if check(ref is not None, '%s: read with the installed GROMACS' % water, err):
                found = [Path(d) for d in ref['library']]
                check(SYSTEM in found and found.index(SYSTEM) < found.index(SHIPPED),
                      '%s: %s comes before ECCE\'s copy' % (water, SYSTEM), ref['library'])
                check(ref['ff'] == got['ff'], '%s: the same force field as from %s' % (water, SYSTEM))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
