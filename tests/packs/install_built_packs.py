#!/usr/bin/env python3
"""CTest fixture of the flag-ON build (#475): install every pack zip the build
made into one folder, which every test then has as ECCE_PACK_DIRS, so tests
that use a packaged code (MOPAC above all) find it as a user would after
`ecce-pack install`.

    install_built_packs.py DEST PACKSDIR
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def main():
    if len(sys.argv) != 3:
        print(__doc__.strip())
        return 1
    dest, packs = Path(sys.argv[1]), Path(sys.argv[2])
    zips = sorted(packs.glob('*.zip'))
    if not zips:
        print('FAIL  no pack zip in %s (target code_packs)' % packs)
        return 1
    home = dest.parent / (dest.name + '-home')     # packs.log, not the real ~/.ECCE
    for d in (dest, home):
        shutil.rmtree(str(d), ignore_errors=True)
        d.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith('ECCE_PACK')}
    env.update(ECCE_PACK_DIRS=str(dest), ECCE_HOME=str(REPO), ECCE_PACK_NO_NETWORK='1',
               ECCE_REALUSERHOME=str(home))
    failed = 0
    for z in zips:
        proc = subprocess.run([sys.executable, str(REPO / 'scripts' / 'ecce-pack'), '--json',
                               'install', str(z)], env=env, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, universal_newlines=True)
        print('%s  %s  %s' % ('ok  ' if proc.returncode == 0 else 'FAIL', z.name, proc.stdout.strip()))
        failed += proc.returncode != 0
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
