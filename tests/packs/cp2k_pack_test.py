#!/usr/bin/env python3
"""CP2K as a pack (#475): the zip (ECCE_CP2K_PACK_ZIP, else built here) holds
exactly the files of tests/packs/expected/CP2K.files; the tree's descriptors do
not know CP2K; installed, the pack's input generator, parse scripts and gensub
give the goldens' bytes; removed, CP2K is no longer provided.

The goldens run on a folder made of the built-in parsers WITHOUT the CP2K files
plus the files `ecce-pack paths` resolves to, so they prove the pack supplies
everything.
"""
import os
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
FILES = Path(__file__).resolve().parent / 'expected' / 'CP2K.files'


def parity(env, *argv):
    proc = subprocess.run([sys.executable] + list(argv), env=env, cwd=str(REPO / 'tests/parsers'),
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          universal_newlines=True, timeout=1800)
    return proc.returncode, proc.stdout[-1500:]


def main():
    sb = Sandbox()
    spec = build_pack.read_spec(REPO / 'packs/CP2K/pack.txt')
    fresh = build_pack.build(spec, sb.root / 'zip')
    built = Path(os.environ.get('ECCE_CP2K_PACK_ZIP') or fresh)
    check(built.read_bytes() == fresh.read_bytes(),
          'the build\'s zip is the tree\'s files, reproducibly (%s)' % built)
    with zipfile.ZipFile(str(built)) as z:
        names = sorted(z.namelist())
        block = ET.fromstring(z.read('config/CP2K.xml')).find('ResourceType')
    check('CP2K' in build_pack.preinstalled(), 'CP2K comes with ECCE')
    want = FILES.read_text().split()
    check(names == want, 'the zip holds exactly the files of expected/CP2K.files',
          sorted(set(names) ^ set(want)))
    pack_files = [n for n in names if n != 'manifest.json']
    check(block.get('applicationType') == 'CP2K' and block.findtext('MenuItem') and
          sorted(p.get('name') for p in block.iter('ContainedByResource')) == ['project', 'workflow'],
          'its fragment offers CP2K in projects and workflows')
    for icon in block.find('Icons'):
        check(icon.text in [n.split('/', 1)[1] for n in names] or
              (REPO / 'data/client/pixmaps' / icon.text).is_file(), 'its icon %s exists' % icon.tag)
    for fname in build_pack.DESCRIPTORS:
        check('cp2k_es' not in (REPO / 'data/client/config' / fname).read_text(encoding='latin-1'),
              fname + ' in the tree does not know CP2K')

    rc, _, out = sb.run('install', str(built))
    check(rc == 0, 'CP2K pack installs from the zip', out)
    rc, obj, out = sb.run('paths', '--code', 'CP2K')
    resolved = {(f['part'], f['name']): f['path'] for f in (obj or {}).get('files', [])}
    check(rc == 0 and len(resolved) == len(pack_files), 'paths resolves every file of the pack', out)

    folder = sb.root / 'parsers'
    shutil.copytree(str(REPO / 'scripts/parsers'), str(folder))
    for rel in pack_files:
        if rel.startswith('parsers/'):
            (folder / rel.split('/', 1)[1]).unlink()
    for (part, name), path in resolved.items():
        if part == 'parsers':
            shutil.copy2(path, str(folder / name))
    env = sb.env(ECCE_TEST_PARSERS_DIR=str(folder))
    for argv, what in ((['ai_misc2_test.py', '--code', 'cp2k'], 'input generation (ai.cp2k)'),
                       (['cp2k_port_test.py'], 'the parse scripts')):
        rc, out = parity(env, *argv)
        check(rc == 0, '%s from the pack matches the goldens' % what, out)
    rc, out = parity(sb.env(), 'gensub_parity_test.py', '--only', 'CP2K')
    check(rc in (0, 77), 'gensub goldens for CP2K hold with the pack installed', out)

    rc, _, out = sb.run('remove', 'CP2K')
    check(rc == 0, 'remove', out)
    rc, _, out = sb.run('paths', '--code', 'CP2K')
    check(rc == 8 and sb.tree() == [], 'after remove nothing provides CP2K', out)
    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
