#!/usr/bin/env python3
"""G09 as a pack (#475): install from a zip, the code's input generator and
importer give the same bytes as the built-in files (the existing goldens),
gensub's goldens still hold with the pack in the search path, remove, and
the code is no longer provided.

The parser tests run on a folder made of the built-in parsers WITHOUT the
G09 files plus the files `ecce-pack paths` resolves to, so they prove the pack
supplies everything.  gensub staging of the pack's parsers is stage 1b; until
then the gensub step only shows gensub still matches its goldens.
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_fixture                                  # noqa: E402
from packs_lib import Sandbox, Checker, CLI, REPO    # noqa: E402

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

    rc, obj, out = sb.run('install', str(fixtures['good']))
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
    return check.finish('needs scripts/ecce-pack (stage 1a); gensub staging is stage 1b')


if __name__ == '__main__':
    sys.exit(main())
