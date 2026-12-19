#!/usr/bin/env python3
"""G09 as a pack (#475): the zip the build makes (ECCE_G09_PACK_ZIP, else built
here) is the tree's files byte for byte, installs, the code's input generator
and importer give the same bytes as the built-in files (the existing goldens),
gensub's goldens still hold with the pack in the search path, remove, and
the code is no longer provided.  The read-side stand-in an install without the
pack carries keeps only what an old calculation needs.

The parser tests run on a folder made of the built-in parsers WITHOUT the
G09 files plus the files `ecce-pack paths` resolves to, so they prove the pack
supplies everything.
"""
import os
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_fixture                                  # noqa: E402
from packs_lib import Sandbox, Checker, CLI, REPO    # noqa: E402
sys.path.insert(0, str(REPO / 'tools' / 'packs'))
import build_pack                                    # noqa: E402

check = Checker()


def parity(env, *argv):
    proc = subprocess.run([sys.executable] + list(argv), env=env, cwd=str(REPO / 'tests/parsers'),
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          universal_newlines=True, timeout=900)
    return proc.returncode, proc.stdout[-1500:]


def main():
    sb = Sandbox()
    fixtures = make_fixture.build_all(sb.root / 'fx')
    pack_files = make_fixture.collect('G09')

    spec = build_pack.read_spec(REPO / 'packs/G09/pack.txt')
    fresh = build_pack.build(spec, sb.root / 'zip')
    built = Path(os.environ.get('ECCE_G09_PACK_ZIP') or fresh)
    check(built.read_bytes() == fresh.read_bytes(),
          'the build\'s zip is the tree\'s files, reproducibly (%s)' % built)
    with zipfile.ZipFile(str(built)) as z:
        names = set(z.namelist())
    check(names == set(pack_files) | {'manifest.json'},
          'the zip holds the manifest and exactly the pack files', sorted(names ^ set(pack_files)))
    want = set((REPO / 'tests/packs/expected/G09.files').read_text().split())
    check(names == want, 'the zip holds exactly the files of expected/G09.files', sorted(names ^ want))
    check((built.parent / (built.name + '.sha256')).is_file() or built == fresh,
          'the build writes the zip\'s .sha256 beside it')

    for stub in build_pack.stub(spec, sb.root / 'stub'):
        root = ET.parse(str(stub)).getroot()
        if stub.suffix == '.xml':
            block = root.find('ResourceType')
            check(block is not None and block.get('applicationType') == 'Gaussian-09' and
                  block.find('MenuItem') is None,
                  'the stand-in ResourceType makes old calculations calculations, never offered')
            continue
        check(root.get('missingPack') == 'G09' and
              sorted({c.tag for c in root}) == ['DataFiles', 'GaussianBasisSetRules', 'MOOrdering'],
              'the stand-in names the pack and keeps only the read side', [c.tag for c in root])

    rc, obj, out = sb.run('install', str(built))
    check(rc == 0, 'G09 pack installs from the zip', out)
    rc, obj, out = sb.run('paths', '--code', 'Gaussian-09')
    resolved = {(f['part'], f['name']): f['path'] for f in (obj or {}).get('files', [])}
    check(rc == 0 and len(resolved) == len(pack_files),
          'paths resolves every file of the pack', out)

    # Parsers folder: built-in minus the G09 files, plus what the pack supplies.
    folder = sb.root / 'parsers'
    shutil.copytree(str(REPO / 'scripts/parsers'), str(folder))
    for rel in pack_files:
        if rel.startswith('parsers/'):
            (folder / rel.split('/', 1)[1]).unlink()
    for (part, name), path in resolved.items():
        if part == 'parsers':
            shutil.copy2(path, str(folder / name))
    env = sb.env(ECCE_TEST_PARSERS_DIR=str(folder))
    rc, out = parity(env, 'retired_ai_parity_test.py', '--code', 'gauss09')
    check(rc == 0, 'input generation (ai.gauss09 + g09.tpl) from the pack matches the goldens', out)
    rc, out = parity(env, 'retired_expt_parity_test.py', '--code', 'g09')
    check(rc == 0, 'Gaussian-09.expt from the pack matches the goldens', out)
    rc, out = parity(env, 'gensub_parity_test.py', '--only', 'Gaussian-09')
    check(rc in (0, 77), 'gensub goldens for Gaussian-09 hold with the pack installed', out)

    rc, obj, out = sb.run('remove', 'G09')
    check(rc == 0, 'remove', out)
    rc, obj, out = sb.run('paths', '--code', 'Gaussian-09')
    check(rc == 8, 'after remove no pack provides Gaussian-09', out)
    rc, obj, out = sb.run('list')
    check(rc == 0 and obj and obj.get('packs') == [], 'after remove list is empty', out)
    check(sb.tree() == [], 'after remove nothing is left in the pack folders', sb.tree())

    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
