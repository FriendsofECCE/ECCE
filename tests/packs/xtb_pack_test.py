#!/usr/bin/env python3
"""xTB, CREST, MLP and ORCA as packs (#475): the zip (ECCE_PACK_ZIP, else built here) holds exactly
expected/<pack>.files; the ResourceType is the pack's alone; the stand-ins keep
the read side; installed, the pack's scripts give the goldens' bytes, and so
does gensub; removed, no pack provides the code.  xtb_parse.py, which most
codes' scripts import, is not in the pack.

The goldens run on the built-in parsers WITHOUT the pack's files plus those
`ecce-pack paths` resolves, so they prove the pack supplies everything.
"""
import argparse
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

# pack (also the code's name): ResourceType, tests of its scripts
PACKS = {
    'CREST': ('crest_es', (('crest_mlp_bytes_test.py', 'the scripts and the importer'),
                           ('crest_hostguest_test.py', 'the host and guest scripts'))),
    'MLP': ('mlp_es', (('crest_mlp_bytes_test.py', 'the scripts and the importer'),)),
    'ORCA': ('orca_es', (('ai_orca_test.py', 'input generation (ai.orca)'),
                         ('orca_bytes_test.py', 'the parse scripts, part a'),
                         ('orca_port_test.py', 'the parse scripts, part b'),
                         ('orca_c_bytes_test.py', 'the parse scripts, part c'),
                         ('orca_irc_orbitals_test.py', 'the orbitals along an IRC'),
                         ('orca_scan_orbitals_test.py', 'the orbitals along a scan'),
                         ('expt_port_test.py --code orca', 'the importer'))),
    'xTB': ('xtb_es', (('xtb_bytes_test.py', 'the parse scripts and the importer'),
                       ('xtb_import_test.py', 'the import of a run with its companion files'),
                       ('xtb_trace_ps_test.py', 'the orbitals'))),
}
check = Checker()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--pack', choices=sorted(PACKS), default='xTB')
    pack = ap.parse_args().pack
    rtype, tests = PACKS[pack]
    sb = Sandbox()
    spec = build_pack.read_spec(REPO / 'packs' / pack / 'pack.txt')
    fresh = build_pack.build(spec, sb.root / 'zip')
    built = Path(os.environ.get('ECCE_PACK_ZIP') or fresh)
    check(built.read_bytes() == fresh.read_bytes(),
          'the build\'s zip is the tree\'s files, reproducibly (%s)' % built)
    with zipfile.ZipFile(str(built)) as z:
        names = sorted(z.namelist())
        block = ET.fromstring(z.read('config/%s.xml' % pack)).find('ResourceType')
    want = (REPO / 'tests/packs/expected' / (pack + '.files')).read_text().split()
    check(names == want, 'the zip holds exactly the expected files', sorted(set(names) ^ set(want)))
    pack_files = [n for n in names if n != 'manifest.json']
    check(pack in build_pack.preinstalled() and not spec['pack_only'], 'the pack comes with ECCE')

    parents = sorted(p.get('name') for p in block.iter('ContainedByResource'))
    check(block.get('name') == rtype and block.get('applicationType') == pack and
          block.findtext('MenuItem') == 'New %s Calculation...' % block.find('CodeEntry').get('label', pack),
          'the fragment is the code\'s ResourceType, offered in New')
    check(block.find('ListPlace') is not None and block.find('CodeEntry') is not None,
          'it says its place in the lists and its texts')
    check(parents == ['project', 'workflow'], 'projects and workflows hold it', parents)
    for fname in build_pack.DESCRIPTORS:
        path = REPO / 'data/client/config' / fname
        check(rtype not in types(path) and
              '<ContainsResource name="%s"/>' % rtype not in path.read_text(encoding='latin-1'),
              '%s no longer registers it' % fname)

    for stub in build_pack.stub(spec, sb.root / 'stub'):
        root = ET.parse(str(stub)).getroot()
        if stub.suffix == '.xml':
            b = root.find('ResourceType')
            check(b.get('applicationType') == pack and b.find('MenuItem') is None,
                  'the stand-in ResourceType is never offered')
            continue
        check(root.get('missingPack') == pack and root.find('DataFiles') is not None and
              {c.tag for c in root} <= set(build_pack.STUB_KEEP),
              'the stand-in names the pack and keeps only the read side', [c.tag for c in root])

    rc, obj, out = sb.run('install', str(built))
    check(rc == 0, 'the pack installs from the zip', out)
    rc, obj, out = sb.run('paths', '--code', pack)
    resolved = {(f['part'], f['name']): f['path'] for f in (obj or {}).get('files', [])}
    check(rc == 0 and len(resolved) == len(pack_files), 'paths resolves every file of the pack', out)

    folder = sb.root / 'parsers'
    shutil.copytree(str(REPO / 'scripts/parsers'), str(folder),
                    ignore=lambda d, n: [x for x in n if 'parsers/' + x in pack_files or x == '__pycache__'])
    if pack == 'CREST':                 # it needs the program xtb, no file of the pack xTB
        for p in (folder / 'ai.xtb', *folder.glob('xtb.*')):
            p.unlink()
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
    for script, what in tests:
        rc, out = parity(env, *script.split())
        check(rc in (0, 77), '%s from the pack match the goldens%s' %
              (what, ' (SKIPPED)' if rc == 77 else ''), out)
    rc, out = parity(sb.env(), 'gensub_parity_test.py', '--only', pack)
    check(rc in (0, 77), 'gensub goldens hold with the pack installed', out)

    rc, obj, out = sb.run('remove', pack)
    check(rc == 0, 'remove', out)
    rc, obj, out = sb.run('paths', '--code', pack)
    check(rc == 8 and sb.tree() == [], 'after remove no pack provides it and nothing is left', out)

    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
