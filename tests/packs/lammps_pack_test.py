#!/usr/bin/env python3
"""LAMMPS as a pack only (#1171): the zip holds exactly the files of
tests/packs/expected/LAMMPS.files; the tree's descriptors do not know LAMMPS;
the pack's files alone write and check the decks; with an install to look at
(ECCE_TEST_HOME) none of the files are in it, whichever way it was built.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from packs_lib import Sandbox, Checker, REPO         # noqa: E402
sys.path.insert(0, str(REPO / 'tools' / 'packs'))
import build_pack                                    # noqa: E402

check = Checker()
FILES = Path(__file__).resolve().parent / 'expected' / 'LAMMPS.files'


def main():
    sb = Sandbox()
    spec = build_pack.read_spec(REPO / 'packs/LAMMPS/pack.txt')
    zpath = build_pack.build(spec, sb.root / 'zip')
    with zipfile.ZipFile(str(zpath)) as z:
        names = sorted(z.namelist())
        page = z.read('help/lammps.html').decode('utf-8')
        potentials = json.loads(z.read('manifest.json').decode('utf-8')).get('potentials', [])
        block = ET.fromstring(z.read('config/LAMMPS.xml')).find('ResourceType')
    want = FILES.read_text().split()
    check(spec['pack_only'], 'pack.txt says pack_only')
    check(names == want, 'the zip holds exactly the files of expected/LAMMPS.files', sorted(set(names) ^ set(want)))
    check(block.get('applicationType') == 'LAMMPS' and block.findtext('MenuItem') and
          sorted(p.get('name') for p in block.iter('ContainedByResource')) == ['project', 'workflow'],
          'its fragment offers LAMMPS in projects and workflows')
    for fname in build_pack.DESCRIPTORS:
        check('LAMMPS' not in (REPO / 'data/client/config' / fname).read_text(encoding='latin-1'),
              fname + ' in the tree does not know LAMMPS')

    listed = json.loads((REPO / 'scripts/parsers/lammps_potentials.json').read_text())
    check([p['file'] for p in potentials] == [e['file'] for e in listed] and all(set(p) == set(build_pack.POTENTIAL_KEYS) for p in potentials),
          'the manifest names the potential files with source, licence and package', potentials)
    check(not [n for n in names if 'ffield' in n], 'and the pack carries none of them')
    try:
        build_pack.potentials(spec, {'parsers/lammps_potentials.json': b'[{"file": "x", "elements": ["H"]}]'})
        refused = ''
    except RuntimeError as exc:
        refused = str(exc)
    check('licence' in refused, 'an entry without its licence is refused', refused)

    table = [w for line in (REPO / 'scripts/parsers/lammps.desc').read_text().splitlines()
             for w in re.findall(r'\[(\w+)\]', line)]
    check('SPECIESTAB' in table and build_pack._property_keys(REPO / 'packs/LAMMPS/properties/properties') ==
          {'SPECIESTAB'}, 'the pack brings the key of its table')
    check(b'>TablePlotPropertyPanel<' in build_pack.properties(spec)['properties/panels.xml'],
          'and a panel that plots it')

    links = set(re.findall(r'href="([\w-]+)\.html', page))
    lost = [n for n in links if not (REPO / 'help/src' / (n + '.md')).exists()]
    check(links and not lost, 'the help page links to pages ECCE has', lost)

    built = [n for n in names if n.split('/')[0] in build_pack.PARTS]
    inst = os.environ.get('ECCE_TEST_HOME')
    if inst:
        found = [n for n in built if os.path.exists(os.path.join(
            inst, build_pack.PARTS[n.split('/')[0]], n.split('/', 1)[1]))]
        check(not found, 'the install has none of the pack\'s files', found)
    else:
        print('note  no install to look at (ECCE_TEST_HOME)')

    rc, _, out = sb.run('install', str(zpath))
    check(rc == 0, 'the pack installs', out)
    folder = sb.root / 'parsers'
    shutil.copytree(str(REPO / 'scripts/parsers'), str(folder))
    for name in built:
        if name.startswith('parsers/'):
            (folder / name.split('/', 1)[1]).unlink()
            shutil.copy2(str(sb.user / 'LAMMPS' / name), str(folder))
    # PATH without the programs: the decks only, the runs have tests of their own.
    for test in ('input_test.py', 'data_test.py', 'beads_test.py', 'reaxff_test.py'):
        proc = subprocess.run([sys.executable, str(REPO / 'tests/lammps' / test)],
                              env=sb.env(ECCE_TEST_PARSERS_DIR=str(folder), PATH='/nonexistent'),
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        check(proc.returncode in (0, 77), 'the pack\'s files pass tests/lammps/' + test, proc.stdout)
    rc, _, out = sb.run('remove', 'LAMMPS')
    check(rc == 0 and sb.tree() == [], 'remove leaves nothing', out)
    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
