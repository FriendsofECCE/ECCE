#!/usr/bin/env python3
"""GROMACS as a pack (#475): the zip (ECCE_PACK_ZIP, else built here) holds
exactly expected/GROMACS.files; its seven ResourceTypes are the pack's alone;
what
LAMMPS and ECCE-MD share with it is not in it; the C++ asks Ecce::codeFile for
the scripts it runs; installed, the pack's scripts give the goldens' bytes and
so does gensub.
"""
import os
import re
import shutil
import sys
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from packs_lib import Sandbox, Checker, REPO         # noqa: E402
from mopac_pack_test import parity, types            # noqa: E402
sys.path.insert(0, str(REPO / 'tools' / 'packs'))
import build_pack                                    # noqa: E402

PACK = 'GROMACS'
TASKS = ['gromacs_md_prepare', 'gromacs_md_optimize', 'gromacs_md_energy',
         'gromacs_md_equilibrate', 'gromacs_md_dynamics']
TYPES = {'gromacs_md_study': ['project'], 'gromacs_md_run': ['project', 'workflow'],
         **{t: ['gromacs_md_study'] for t in TASKS}}
check = Checker()


def main():
    sb = Sandbox()
    spec = build_pack.read_spec(REPO / 'packs' / PACK / 'pack.txt')
    fresh = build_pack.build(spec, sb.root / 'zip')
    built = Path(os.environ.get('ECCE_PACK_ZIP') or fresh)
    check(built.read_bytes() == fresh.read_bytes(),
          'the build\'s zip is the tree\'s files, reproducibly (%s)' % built)
    with zipfile.ZipFile(str(built)) as z:
        names = sorted(z.namelist())
        fragment = ET.fromstring(z.read('config/%s.xml' % PACK))
    want = (REPO / 'tests/packs/expected' / (PACK + '.files')).read_text().split()
    check(names == want, 'the zip holds exactly the expected files', sorted(set(names) ^ set(want)))
    pack_files = [n for n in names if n != 'manifest.json']
    check(PACK in build_pack.preinstalled() and not spec['pack_only'], 'the pack comes with ECCE')

    blocks = {b.get('name'): b for b in fragment.iter('ResourceType')}
    parents = {n: [p.get('name') for p in b.iter('ContainedByResource')] for n, b in blocks.items()}
    check(parents == TYPES, 'the study, its tasks and the calculation from files, each with its holder', parents)
    check(all(b.get('applicationType') == PACK and b.findtext('MenuItem') for b in blocks.values()),
          'each is offered in New')
    study = blocks['gromacs_md_study']
    held = [c.get('name') for c in study.iter('ContainsResource')]
    check(held == TASKS + ['project'], 'the study lists its tasks in the order of the work', held)
    check(study.find('ListPlace') is not None and study.find('CodeEntry') is not None and
          blocks['gromacs_md_run'].find('ListPlace') is not None, 'they say their place in the lists')
    for fname in build_pack.DESCRIPTORS:
        path = REPO / 'data/client/config' / fname
        check(PACK not in types(path).values() and
              '<ContainsResource name="gromacs' not in path.read_text(encoding='latin-1'),
              '%s no longer registers it' % fname)

    for stub in build_pack.stub(spec, sb.root / 'stub'):
        root = ET.parse(str(stub)).getroot()
        if stub.suffix == '.xml':
            stand = {b.get('name') for b in root.iter('ResourceType')}
            check(stand == set(TYPES) and next(root.iter('MenuItem'), None) is None,
                  'the stand-in has all types and offers none', stand)
            continue
        check(root.get('missingPack') == PACK and root.find('DataFiles') is not None and
              {c.tag for c in root} <= set(build_pack.STUB_KEEP),
              'the stand-in names the pack and keeps only the read side', [c.tag for c in root])

    for src in ('src/wxgui/mdtools/MDEdBase.C', 'src/apps/gmxprepare/GmxPrepare.C',
                'src/dsm/edsiimpl/UmbrellaWindows.C'):
        text = (REPO / src).read_text(encoding='latin-1')
        check('ecceDataControllersPath' not in text and 'codeFile(Ecce::CodeParsers' in text,
              '%s looks for the script in the packs' % src)

    rc, obj, out = sb.run('install', str(built))
    check(rc == 0, 'the pack installs from the zip', out)
    rc, obj, out = sb.run('paths', '--code', PACK)
    resolved = {(f['part'], f['name']): f['path'] for f in (obj or {}).get('files', [])}
    check(rc == 0 and len(resolved) == len(pack_files), 'paths resolves every file of the pack', out)

    folder = sb.root / 'parsers'
    shutil.copytree(str(REPO / 'scripts/parsers'), str(folder),
                    ignore=lambda d, n: [x for x in n if 'parsers/' + x in pack_files or x == '__pycache__'])
    left = sorted(p.name for p in folder.iterdir() if re.search('gromacs|gmx|grompp', p.name))
    # gromacs.md: LAMMPS and ECCE-MD read its output; gmx_box/gmx_crystal: LAMMPS packs its boxes with them.
    check(left == ['gmx_box.py', 'gmx_crystal.py', 'gromacs.md'], 'only what other codes share stays in the install', left)
    mine = {Path(n).name for n in pack_files if n.startswith('parsers/')}
    users = [p.name for p in folder.iterdir() if p.is_file() and mine &
             set(re.findall(r'^Script=(\S+)', p.read_text(encoding='latin-1'), re.M))]
    check(not users, 'no other code\'s .desc runs a script of the pack', users)
    modules = {Path(n).stem for n in mine if n.endswith('.py')}
    users = [p.name for p in folder.iterdir() if p.is_file() and modules &
             set(re.findall(r'^\s*(?:from|import) (\w+)', p.read_text(encoding='latin-1'), re.M))]
    check(not users, 'no script outside the pack imports a module of the pack', users)
    for (part, name), path in resolved.items():
        if part == 'parsers':
            shutil.copy2(path, str(folder / name))
    env = sb.env(ECCE_TEST_PARSERS_DIR=str(folder))
    for script, what in (('gromacs_bytes_test.py', 'the parse scripts'),
                         ('ai_misc2_test.py --code gromacs', 'input generation (ai.gromacs)'),
                         ('mdmisc_port_test.py', 'md.gmxtask, md.gmxprep, gromacs.prepare'),
                         ('../gromacs_md/launchpp_python_test.py', 'gromacs.launchpp, gromacs.mkndx'),
                         ('../gromacs_md/gmx_ions_test.py', 'the names of lone ions'),
                         ('../gromacs_md/pull_test.py', 'pulling')):
        rc, out = parity(env, *script.split())
        check(rc in (0, 77), '%s from the pack match the goldens%s' %
              (what, ' (SKIPPED)' if rc == 77 else ''), out)
    rc, out = parity(sb.env(), 'gensub_parity_test.py', '--only', PACK)
    check(rc in (0, 77), 'gensub goldens hold with the pack installed', out)

    rc, obj, out = sb.run('remove', PACK)
    check(rc == 0, 'remove', out)
    rc, obj, out = sb.run('paths', '--code', PACK)
    check(rc == 8 and sb.tree() == [], 'after remove no pack provides it and nothing is left', out)

    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
