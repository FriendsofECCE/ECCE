#!/usr/bin/env python3
"""MOPAC as a pack (#475): the zip the build makes (ECCE_MOPAC_PACK_ZIP, else
built here) holds exactly the files of tests/packs/expected/MOPAC.files, byte
for byte; the stand-ins and the install's descriptors lose MOPAC and nothing
else; installed, the pack's input generator, parse scripts and importer give
the goldens' bytes, and so does gensub; removed, MOPAC is no longer provided.

The parser goldens run on a folder made of the built-in parsers WITHOUT the
MOPAC files plus the files `ecce-pack paths` resolves to, so they prove the
pack supplies everything.
"""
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
FILES = Path(__file__).resolve().parent / 'expected' / 'MOPAC.files'


def parity(env, *argv):
    proc = subprocess.run([sys.executable] + list(argv), env=env, cwd=str(REPO / 'tests/parsers'),
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          universal_newlines=True, timeout=1800)
    return proc.returncode, proc.stdout[-1500:]


def types(path):
    root = ET.parse(str(path)).getroot()
    return {b.get('name'): b.get('applicationType') for b in root.iter('ResourceType')}


def main():
    sb = Sandbox()
    spec = build_pack.read_spec(REPO / 'packs/MOPAC/pack.txt')
    fresh = build_pack.build(spec, sb.root / 'zip')
    built = Path(os.environ.get('ECCE_MOPAC_PACK_ZIP') or fresh)
    check(built.read_bytes() == fresh.read_bytes(),
          'the build\'s zip is the tree\'s files, reproducibly (%s)' % built)
    with zipfile.ZipFile(str(built)) as z:
        names = sorted(z.namelist())
        fragment = z.read('config/MOPAC.xml')
    want = FILES.read_text().split()
    check(names == want, 'the zip holds exactly the files of expected/MOPAC.files',
          sorted(set(names) ^ set(want)))
    pack_files = [n for n in names if n != 'manifest.json']

    block = ET.fromstring(fragment).find('ResourceType')
    parents = sorted(p.get('name') for p in block.iter('ContainedByResource'))
    check(block.get('applicationType') == 'MOPAC' and block.findtext('MenuItem'),
          'the pack\'s fragment is MOPAC\'s ResourceType, offered in New')
    check(parents == ['project', 'workflow'],
          'the fragment names every type that held MOPAC as a parent', parents)

    for stub in build_pack.stub(spec, sb.root / 'stub'):
        root = ET.parse(str(stub)).getroot()
        if stub.suffix == '.xml':
            b = root.find('ResourceType')
            check(b is not None and b.get('applicationType') == 'MOPAC' and b.find('MenuItem') is None,
                  'the stand-in ResourceType makes old calculations calculations, never offered')
            continue
        check(root.get('missingPack') == 'MOPAC' and
              {c.tag for c in root} <= {'DataFiles', 'GaussianBasisSetRules', 'MOOrdering'} and
              root.find('DataFiles') is not None,
              'the stand-in names the pack and keeps only the read side', [c.tag for c in root])

    # The install's descriptors: the build's (ECCE_PACK_DESCRIPTORS), else made here.
    descdir = Path(os.environ.get('ECCE_PACK_DESCRIPTORS') or '')
    if not os.environ.get('ECCE_PACK_DESCRIPTORS'):
        descdir = sb.root / 'desc'
        build_pack.descriptors([build_pack.read_spec(p) for p in sorted(REPO.glob('packs/*/pack.txt'))],
                               descdir)
    for fname in build_pack.DESCRIPTORS:
        tree, inst = types(REPO / 'data/client/config' / fname), types(descdir / fname)
        lost = {k: v for k, v in tree.items() if k not in inst}
        check(lost == {'mopac_es': 'MOPAC'} and all(inst[k] == tree[k] for k in inst),
              '%s in the install lacks MOPAC and nothing else' % fname, lost)
        text = (descdir / fname).read_text(encoding='latin-1')
        check(not re.search(r'<ContainsResource name="mopac_es"/>', text),
              '%s: no type still contains mopac_es' % fname)

    rc, obj, out = sb.run('install', str(built))
    check(rc == 0, 'MOPAC pack installs from the zip', out)
    rc, obj, out = sb.run('paths', '--code', 'MOPAC')
    resolved = {(f['part'], f['name']): f['path'] for f in (obj or {}).get('files', [])}
    check(rc == 0 and len(resolved) == len(pack_files),
          'paths resolves every file of the pack', out)

    folder = sb.root / 'parsers'
    shutil.copytree(str(REPO / 'scripts/parsers'), str(folder))
    for rel in pack_files:
        if rel.startswith('parsers/'):
            (folder / rel.split('/', 1)[1]).unlink()
    for (part, name), path in resolved.items():
        if part == 'parsers':
            shutil.copy2(path, str(folder / name))
    env = sb.env(ECCE_TEST_PARSERS_DIR=str(folder))
    for argv, what in ((['ai_inputs_test.py', '--only', 'mopac'], 'input generation (ai.mopac)'),
                       (['mopac_a_bytes_test.py'], 'parse scripts, part A'),
                       (['mopac_part_b_test.py'], 'parse scripts, part B'),
                       (['expt_port_test.py', '--code', 'mopac'], 'the importer MOPAC.expt')):
        rc, out = parity(env, *argv)
        check(rc == 0, '%s from the pack matches the goldens' % what, out)
    rc, out = parity(sb.env(), 'gensub_parity_test.py', '--only', 'MOPAC')
    check(rc in (0, 77), 'gensub goldens for MOPAC hold with the pack installed', out)

    rc, obj, out = sb.run('remove', 'MOPAC')
    check(rc == 0, 'remove', out)
    rc, obj, out = sb.run('paths', '--code', 'MOPAC')
    check(rc == 8, 'after remove no pack provides MOPAC', out)
    check(sb.tree() == [], 'after remove nothing is left in the pack folders', sb.tree())

    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
