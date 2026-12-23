#!/usr/bin/env python3
"""NWChem and its MD as one pack (#475): the zip (ECCE_PACK_ZIP, else built here)
holds exactly expected/NWChem.files; its six ResourceTypes are the pack's alone;
installed, its scripts give the goldens' bytes, and so does gensub; removed, no
pack provides the codes.  What other codes import stays in the install."""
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

TYPES = {'nwchem_es': 'NWChem', 'nwchem_md_study': 'MDStudy', 'nwchem_md_prepare': 'NWChemMD',
         'nwchem_md_optimize': 'NWChemMD', 'nwchem_md_energy': 'NWChemMD', 'nwchem_md_dynamics': 'NWChemMD'}
TESTS = ('ai_nwchem_test.py', 'nwchem_a_bytes_test.py', 'nwchem_b_port_test.py', 'nwchem_basis_forms_test.py')
check = Checker()


def main():
    sb = Sandbox()
    spec = build_pack.read_spec(REPO / 'packs/NWChem/pack.txt')
    fresh = build_pack.build(spec, sb.root / 'zip')
    built = Path(os.environ.get('ECCE_PACK_ZIP') or fresh)
    check(built.read_bytes() == fresh.read_bytes(), 'the build\'s zip is the tree\'s files (%s)' % built)
    with zipfile.ZipFile(str(built)) as z:
        names = sorted(z.namelist())
        blocks = {b.get('name'): b for b in ET.fromstring(z.read('config/NWChem.xml')).findall('ResourceType')}
    want = (REPO / 'tests/packs/expected/NWChem.files').read_text().split()
    check(names == want, 'the zip holds exactly the expected files', sorted(set(names) ^ set(want)))
    pack_files = [n for n in names if n != 'manifest.json']
    check('NWChem' in build_pack.preinstalled() and not spec['pack_only'], 'the pack comes with ECCE')

    check({n: b.get('applicationType') for n, b in blocks.items()} == TYPES,
          'the fragment holds the calculation, the MD study and its tasks', list(blocks))
    parents = {n: sorted(p.get('name') for p in b.iter('ContainedByResource')) for n, b in blocks.items()}
    check(parents.pop('nwchem_es') == ['gas_reaction_study', 'project', 'workflow'] and
          parents.pop('nwchem_md_study') == ['project'] and
          all(p == ['nwchem_md_study'] for p in parents.values()), 'each has its former holders', parents)
    for fname in build_pack.DESCRIPTORS:
        path = REPO / 'data/client/config' / fname
        check(not set(TYPES) & set(types(path)) and
              '<ContainsResource name="nwchem_' not in path.read_text(encoding='latin-1'),
              '%s no longer registers them' % fname)
    for stub in build_pack.stub(spec, sb.root / 'stub'):
        root = ET.parse(str(stub)).getroot()
        if stub.suffix == '.xml':
            check(all(b.find('MenuItem') is None for b in root.findall('ResourceType')) and
                  len(root.findall('ResourceType')) == len(TYPES), 'the stand-in types are never offered')
        else:
            check(root.get('missingPack') == 'NWChem' and {c.tag for c in root} <= set(build_pack.STUB_KEEP),
                  '%s names the pack and keeps only the read side' % stub.name)

    rc, obj, out = sb.run('install', str(built))
    check(rc == 0, 'the pack installs from the zip', out)
    rc, obj, out = sb.run('paths', '--code', 'NWChemMD')
    resolved = {(f['part'], f['name']): f['path'] for f in (obj or {}).get('files', [])}
    check(rc == 0 and len(resolved) == len(pack_files), 'paths resolves every file of the pack', out)

    folder = sb.root / 'parsers'
    shutil.copytree(str(REPO / 'scripts/parsers'), str(folder),
                    ignore=lambda d, n: [x for x in n if 'parsers/' + x in pack_files or x == '__pycache__'])
    mine = {Path(n).name for n in pack_files if n.startswith('parsers/')}
    modules = {Path(n).stem for n in mine if n.endswith('.py')}
    text = {p.name: p.read_text(encoding='latin-1') for p in folder.iterdir() if p.is_file()}
    users = [n for n, t in text.items() if modules & set(re.findall(r'^\s*(?:from|import) (\w+)', t, re.M))]
    check(not users, 'no script outside the pack imports a module of the pack', users)
    users = [n for n, t in text.items() if mine & set(re.findall(r'^Script=(\S+)', t, re.M))]
    check(users == ['metadyn.desc'], 'only metadynamics, which no type offers, runs its scripts', users)
    for (part, name), path in resolved.items():
        if part == 'parsers':
            shutil.copy2(path, str(folder / name))
    env = sb.env(ECCE_TEST_PARSERS_DIR=str(folder))
    for script in TESTS:
        rc, out = parity(env, script)
        check(rc in (0, 77), '%s with the pack\'s scripts%s' % (script, ' (SKIPPED)' if rc == 77 else ''), out)
    for code in ('NWChem', 'NWChemMD'):
        rc, out = parity(sb.env(), 'gensub_parity_test.py', '--only', code)
        check(rc in (0, 77), '%s: gensub goldens hold with the pack installed' % code, out)

    rc, obj, out = sb.run('remove', 'NWChem')
    check(rc == 0, 'remove', out)
    rc, obj, out = sb.run('paths', '--code', 'NWChem')
    check(rc == 8 and sb.tree() == [], 'after remove no pack provides it and nothing is left', out)
    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
