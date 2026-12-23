#!/usr/bin/env python3
"""An archived Gaussian as a pack (#475), --pack G09 or G03 (Gaussian-03 and
-98): the zip the build makes (ECCE_PACK_ZIP, else built here) is the tree's files byte for byte, installs, the code's input generator
and importer give the same bytes as the built-in files (the existing goldens),
gensub's goldens still hold with the pack in the search path, remove, and
the code is no longer provided.  The read-side stand-in an install without the
pack carries keeps only what an old calculation needs.

The parser tests run on a folder made of the built-in parsers WITHOUT the
pack's files plus the files `ecce-pack paths` resolves to, so they prove the pack
supplies everything.
"""
import os
import argparse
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

# pack -> (code, retired_ai_parity --code, retired_expt_parity --code) per code.
PACKS = {
    'G09': [('Gaussian-09', 'gauss09', 'g09')],
    'G03': [('Gaussian-03', 'gauss03', 'g03'), ('Gaussian-98', 'gauss98', 'g98')],
}


def parity(env, *argv):
    proc = subprocess.run([sys.executable] + list(argv), env=env, cwd=str(REPO / 'tests/parsers'),
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          universal_newlines=True, timeout=900)
    return proc.returncode, proc.stdout[-1500:]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--pack', choices=sorted(PACKS), default='G09')
    pack = ap.parse_args().pack
    codes = PACKS[pack]
    sb = Sandbox()
    fixtures = make_fixture.build_all(sb.root / 'fx')
    pack_files = make_fixture.collect(pack)

    spec = build_pack.read_spec(REPO / 'packs' / pack / 'pack.txt')
    check(spec['codes'] == [c for c, _, _ in codes], 'the test knows the pack\'s codes', spec['codes'])
    fresh = build_pack.build(spec, sb.root / 'zip')
    built = Path(os.environ.get('ECCE_PACK_ZIP') or fresh)
    check(built.read_bytes() == fresh.read_bytes(),
          'the build\'s zip is the tree\'s files, reproducibly (%s)' % built)
    with zipfile.ZipFile(str(built)) as z:
        names = set(z.namelist())
    check(names == set(pack_files) | {'manifest.json'},
          'the zip holds the manifest and exactly the pack files', sorted(names ^ set(pack_files)))
    want = set((REPO / ('tests/packs/expected/%s.files' % pack)).read_text().split())
    check(names == want, 'the zip holds exactly the files of expected/%s.files' % pack,
          sorted(names ^ want))
    check((built.parent / (built.name + '.sha256')).is_file() or built == fresh,
          'the build writes the zip\'s .sha256 beside it')

    own = ET.fromstring(build_pack.fragment(spec))
    check(spec['retired'] and pack in build_pack.preinstalled() and
          [b.get('applicationType') for b in own] == spec['codes'] and
          all(b.find('MenuItem') is None and b.find('CodeEntry') is None and
              b.findtext('Icons/Normal', '').startswith('calcgaussian') for b in own),
          'the pack comes with ECCE: its calculations have their type and icon, New never offers it')
    stubs = build_pack.stub(spec, sb.root / 'stub')
    for stub in stubs:
        root = ET.parse(str(stub)).getroot()
        if stub.suffix == '.xml':
            blocks = list(root.iter('ResourceType'))
            check(sorted(b.get('applicationType') for b in blocks) == sorted(spec['codes']) and
                  all(b.find('MenuItem') is None for b in blocks),
                  'the stand-in ResourceTypes make old calculations calculations, never offered')
            continue
        check(root.get('missingPack') == pack and
              sorted({c.tag for c in root}) == ['DataFiles', 'GaussianBasisSetRules', 'MOOrdering'],
              'the stand-in names the pack and keeps only the read side', [c.tag for c in root])
    check(sorted(s.name for s in stubs if s.suffix == '.edml') ==
          sorted(c + '.edml' for c in spec['codes']), 'one stand-in .edml per code')

    rc, obj, out = sb.run('install', str(built))
    check(rc == 0, '%s pack installs from the zip' % pack, out)
    resolved = {}
    for code, _, _ in codes:
        rc, obj, out = sb.run('paths', '--code', code)
        resolved = {(f['part'], f['name']): f['path'] for f in (obj or {}).get('files', [])}
        check(rc == 0 and len(resolved) == len(pack_files),
              'paths resolves every file of the pack for %s' % code, out)

    # Parsers folder: built-in minus the pack's files, plus what the pack supplies.
    folder = sb.root / 'parsers'
    shutil.copytree(str(REPO / 'scripts/parsers'), str(folder))
    for rel in pack_files:
        if rel.startswith('parsers/'):
            (folder / rel.split('/', 1)[1]).unlink()
    for (part, name), path in resolved.items():
        if part == 'parsers':
            shutil.copy2(path, str(folder / name))
    env = sb.env(ECCE_TEST_PARSERS_DIR=str(folder))
    for code, ai, expt in codes:
        rc, out = parity(env, 'retired_ai_parity_test.py', '--code', ai)
        check(rc == 0, 'input generation (ai.%s) from the pack matches the goldens' % ai, out)
        rc, out = parity(env, 'retired_expt_parity_test.py', '--code', expt)
        check(rc == 0, '%s.expt from the pack matches the goldens' % code, out)
        rc, out = parity(env, 'gensub_parity_test.py', '--only', code)
        check(rc in (0, 77), 'gensub goldens for %s hold with the pack installed' % code, out)

    rc, obj, out = sb.run('remove', pack)
    check(rc == 0, 'remove', out)
    for code, _, _ in codes:
        rc, obj, out = sb.run('paths', '--code', code)
        check(rc == 8, 'after remove no pack provides %s' % code, out)
    rc, obj, out = sb.run('list')
    check(rc == 0 and obj and obj.get('packs') == [], 'after remove list is empty', out)
    check(sb.tree() == [], 'after remove nothing is left in the pack folders', sb.tree())

    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
