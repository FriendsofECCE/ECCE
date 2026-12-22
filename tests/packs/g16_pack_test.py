#!/usr/bin/env python3
"""Gaussian 16 as a pack (#475): the zip (ECCE_G16_PACK_ZIP, else built here)
holds exactly expected/G16.files; its ResourceType is the pack's alone; the
stand-ins keep the read side; installed, the pack's input generator, parse
scripts and importer give the goldens' bytes, and so does gensub; removed, no
pack provides the code.  What it shares with the packs G09 and G03 stays in the
install: without this pack's files their importers still give the goldens.

The goldens run on the built-in parsers WITHOUT the pack's files plus those
`ecce-pack paths` resolves, so they prove the pack supplies everything.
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

PACK, CODE = 'G16', 'Gaussian-16'
check = Checker()


def main():
    sb = Sandbox()
    spec = build_pack.read_spec(REPO / 'packs' / PACK / 'pack.txt')
    fresh = build_pack.build(spec, sb.root / 'zip')
    built = Path(os.environ.get('ECCE_G16_PACK_ZIP') or fresh)
    check(built.read_bytes() == fresh.read_bytes(),
          'the build\'s zip is the tree\'s files, reproducibly (%s)' % built)
    with zipfile.ZipFile(str(built)) as z:
        names = sorted(z.namelist())
        fragment = z.read('config/%s.xml' % PACK)
    want = (REPO / 'tests/packs/expected' / (PACK + '.files')).read_text().split()
    check(names == want, 'the zip holds exactly the expected files', sorted(set(names) ^ set(want)))
    pack_files = [n for n in names if n != 'manifest.json']
    check(PACK in build_pack.preinstalled() and not spec['pack_only'], 'the pack comes with ECCE')

    block = ET.fromstring(fragment).find('ResourceType')
    parents = sorted(p.get('name') for p in block.iter('ContainedByResource'))
    check(block.get('name') == 'gaussian16_es' and block.get('applicationType') == CODE and
          block.findtext('MenuItem') == 'New Gaussian-16 Calculation...',
          'the fragment is the code\'s ResourceType, offered in New')
    check(parents == ['project', 'workflow'], 'projects and workflows hold it', parents)
    for fname in build_pack.DESCRIPTORS:
        path = REPO / 'data/client/config' / fname
        check('gaussian16_es' not in types(path) and
              not re.search(r'<ContainsResource name="gaussian16_es"/>', path.read_text(encoding='latin-1')),
              '%s no longer registers it' % fname)

    for stub in build_pack.stub(spec, sb.root / 'stub'):
        root = ET.parse(str(stub)).getroot()
        if stub.suffix == '.xml':
            b = root.find('ResourceType')
            check(b.get('applicationType') == CODE and b.find('MenuItem') is None,
                  'the stand-in ResourceType is never offered')
            continue
        check(root.get('missingPack') == PACK and root.find('DataFiles') is not None and
              {c.tag for c in root} <= set(build_pack.STUB_KEEP),
              'the stand-in names the pack and keeps only the read side', [c.tag for c in root])

    rc, obj, out = sb.run('install', str(built))
    check(rc == 0, 'the pack installs from the zip', out)
    rc, obj, out = sb.run('paths', '--code', CODE)
    resolved = {(f['part'], f['name']): f['path'] for f in (obj or {}).get('files', [])}
    check(rc == 0 and len(resolved) == len(pack_files), 'paths resolves every file of the pack', out)

    folder = sb.root / 'parsers'
    shutil.copytree(str(REPO / 'scripts/parsers'), str(folder),
                    ignore=lambda d, n: [x for x in n if 'parsers/' + x in pack_files or x == '__pycache__'])
    env = sb.env(ECCE_TEST_PARSERS_DIR=str(folder))
    gone = {Path(n).stem for n in pack_files if n.startswith('parsers/') and n.endswith('.py')}
    users = [p.name for p in folder.iterdir() if p.is_file() and
             gone & set(re.findall(r'^\s*(?:from|import) (\w+)', p.read_text(encoding='latin-1'), re.M))]
    check(not users, 'no script outside the pack imports a module of the pack', users)
    for old in ('g09', 'g03'):
        rc, out = parity(env, 'retired_expt_parity_test.py', '--code', old)
        check(rc == 0, 'the %s importer needs nothing of this pack' % old, out)
    for (part, name), path in resolved.items():
        if part == 'parsers':
            shutil.copy2(path, str(folder / name))
    for argv, what in ((['ai_gauss16_test.py'], 'input generation (ai.gauss16)'),
                       (['g16_a_bytes_test.py'], 'the parse scripts, part a'),
                       (['g16_b_port_test.py'], 'the parse scripts, part b'),
                       (['g16_c_bytes_test.py'], 'the parse scripts, part c'),
                       (['g16_trace_port_test.py'], 'the geometry trace scripts'),
                       (['expt_port_test.py', '--code', 'g16'], 'the importer')):
        rc, out = parity(env, *argv)
        check(rc == 0, '%s from the pack matches the goldens' % what, out)
    rc, out = parity(sb.env(), 'gensub_parity_test.py', '--only', CODE)
    check(rc in (0, 77), 'gensub goldens hold with the pack installed', out)

    rc, obj, out = sb.run('remove', PACK)
    check(rc == 0, 'remove', out)
    rc, obj, out = sb.run('paths', '--code', CODE)
    check(rc == 8 and sb.tree() == [], 'after remove no pack provides it and nothing is left', out)

    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
