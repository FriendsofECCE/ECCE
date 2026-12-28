#!/usr/bin/env python3
"""CTest fixture of the flag-ON build (#475): install every pack zip the build
made into one folder, which every test then has as ECCE_PACK_DIRS, so tests
that use a packaged code (MOPAC above all) find it as a user would after
`ecce-pack install`.  With ECCE-DIALOG given, each installed pack's Theory and
Run Type dialogs are then loaded from their .dlg (#1571), headless, with
`ecce-dialog --inventory` for every theory and run type its .edml lists.

    install_built_packs.py DEST PACKSDIR [ECCE-DIALOG]
"""
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def main():
    if len(sys.argv) not in (3, 4):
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
    if len(sys.argv) == 4:
        failed += dialogs(Path(sys.argv[3]), dest, env)
    return 1 if failed else 0


def dialogs(binary, dest, env):
    """Failures loading the installed packs' .dlg files."""
    failed = 0
    for edml in sorted(dest.glob('*/cap/*.edml')):
        text = edml.read_text(encoding='latin-1')
        editor = re.search(r'<Editor\b([^>]*)>(.*?)</Editor>', text, re.S)
        if not editor:
            continue
        cases = [(c, t, r) for c, t, body in re.findall(
                     r'<Theory\s+category="([^"]*)"\s+name="([^"]*)"[^>]*>(.*?)</Theory>', editor.group(2), re.S)
                 for r in re.findall(r'<runtype>([^<]*)</runtype>', body) or ['']]
        for name in re.findall(r'(?:theory|runtype)dialog="([^"]+)"', editor.group(1)):
            dlg = edml.parent.parent / 'codereg' / (name.rsplit('.', 1)[0] + '.dlg')
            bad = [] if dlg.is_file() else ['missing']
            warned = set()
            for category, theory, runtype in (cases if not bad else []):
                # restore port flag rw debug category theory runtype calc rxn
                # sym nelec mult nfrozen nocc nvirt nmodes
                argv = ['/nonexistent', '0', 'NO_GUIValues', 'Writable', 'DebugOff', category, theory,
                        runtype, 'calc', '0', 'C1', '10', '1', '0', '5', '5', '0']
                proc = subprocess.run([str(binary), '--inventory', str(dlg)] + argv, env=env,
                                      stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
                try:
                    warned.update(json.loads(proc.stdout).get('warnings', []) if proc.returncode == 0 else [])
                except ValueError:
                    proc.returncode = 1
                if proc.returncode != 0:
                    bad.append('%s/%s/%s: %s' % (category, theory, runtype, proc.stderr.strip()[:200]))
            print('%s  %s  %d cases%s%s' % ('FAIL' if bad else 'ok  ', dlg.relative_to(dest), len(cases),
                                            ('; ' + '; '.join(bad[:3])) if bad else '',
                                            ('; warnings: ' + '; '.join(sorted(warned)[:3])) if warned else ''))
            failed += bool(bad)
    return failed


if __name__ == '__main__':
    sys.exit(main())
