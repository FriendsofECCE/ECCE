#!/usr/bin/env python3
"""The packs that come with ECCE (packs/preinstalled.txt, #475): unpacked in
the install they are found without anything in the user's folders, a newer
copy of the user's wins, an older or equal one is not used, and `ecce-pack`
neither removes nor overwrites them.

    preinstalled_test.py [--program PACK_DIRS]

PACK_DIRS (tests/packs/pack_dirs.C) prints the C++ search path, which must be
the same as the Python one in every state.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from packs_lib import Sandbox, Checker, REPO         # noqa: E402
sys.path.insert(0, str(REPO / 'tools' / 'packs'))
import build_pack                                    # noqa: E402
import package_check                                 # noqa: E402

check = Checker()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--program')
    args = ap.parse_args()
    sb = Sandbox()
    home = sb.root / 'ecce'
    layer = home / 'data/client/packs'
    (home / 'data/client/config').mkdir(parents=True)
    shutil.copy(str(REPO / 'data/client/config/Version'), str(home / 'data/client/config'))
    build_pack.unpacked(layer)
    build_pack.descriptors([build_pack.read_spec(p) for p in sorted(REPO.glob('packs/*/pack.txt'))],
                           home / 'data/client/config')
    names = build_pack.preinstalled()
    for spec in sorted(REPO.glob('packs/*/pack.txt')):
        build_pack.stub(build_pack.read_spec(spec), home / 'data/client/config/missing-packs')

    def run(*words, **extra):
        return sb.run(*words, ECCE_HOME=str(home), **extra)

    def same_path(what):
        env = sb.env(ECCE_HOME=str(home))
        code = 'import sys; sys.path.insert(0, %r); import ecce_codefiles as c; print("\\n".join(c.part_dirs("parsers")))'
        py = subprocess.run([sys.executable, '-c', code % str(REPO / 'scripts')], env=env, stdout=subprocess.PIPE,
                            universal_newlines=True).stdout.split('\n')[:-1]
        if args.program:
            cc = subprocess.run([args.program], env=env, stdout=subprocess.PIPE,
                                universal_newlines=True).stdout.split('\n')[:-1]
            slashes = [[os.path.normpath(p) for p in dirs] for dirs in (py, cc)]
            check(slashes[0] == slashes[1], 'C++ and Python look in the same folders: ' + what, (py, cc))
        return py

    check(names and not package_check.problems(home), 'the package check passes on the layer',
          package_check.problems(home))
    rc, obj, out = run('list')
    check(rc == 0 and [(p['name'], p['layer'], p['in_use']) for p in obj['packs']] ==
          [(n, 'ecce', True) for n in sorted(names)], 'list shows them, in use', out)
    rc, _, out = run('verify')
    check(rc == 0, 'verify passes', out)
    (layer / 'MOPAC/parsers/__pycache__').mkdir()
    (layer / 'MOPAC/parsers/__pycache__/x.pyc').write_bytes(b'x')
    rc, _, out = run('verify')
    check(rc == 0, 'and after Python has written its cache there', out)
    shutil.rmtree(str(layer / 'MOPAC/parsers/__pycache__'))
    check(str(layer / 'MOPAC/parsers') in same_path('nothing of the user'), 'MOPAC is found in the layer')

    rc, _, out = run('remove', 'MOPAC')
    check(rc == 7 and 'comes with ECCE' in out and (layer / 'MOPAC').is_dir(), 'remove is refused (7)', out)

    # Three versions of the same pack around the one that comes with ECCE.
    spec = build_pack.read_spec(REPO / 'packs/MOPAC/pack.txt')
    own = spec['version']
    zips = {}
    for key, version in (('older', '0.9'), ('same', own), ('newer', '99.10')):
        zips[key] = build_pack.build(dict(spec, version=version), sb.root / key)
    rc, _, out = run('install', str(zips['same']))
    check(rc == 0 and sb.tree() == [], 'the same version is there already: nothing written (0)', out)
    rc, _, out = run('install', str(zips['older']), '--allow-downgrade')
    check(rc == 7 and sb.tree() == [], 'an older one is refused (7)', out)

    index = build_pack.index(sb.root / 'newer')
    rc, obj, out = run('available', ECCE_PACK_INDEX=str(index))
    check(rc == 0 and [p['status'] for p in obj['packs']] == ['update'], 'available offers the newer one', out)
    rc, _, out = run('update', 'MOPAC', ECCE_PACK_INDEX=str(index))
    check(rc == 0 and (sb.user / 'MOPAC/manifest.json').exists(), 'update puts it into the user folder', out)
    dirs = same_path('a newer copy of the user')
    check(str(sb.user / 'MOPAC/parsers') in dirs and str(layer / 'MOPAC/parsers') not in dirs,
          'the newer copy is used, the other not', dirs)
    rc, obj, out = run('paths', '--code', 'MOPAC')
    check(rc == 0 and {f['layer'] for f in obj['files']} == {'user'}, 'paths says so', out)
    rc, _, out = run('remove', 'MOPAC')
    check(rc == 0 and 'stays' in out and str(layer / 'MOPAC/parsers') in same_path('removed again'),
          'remove takes the copy only', out)

    # What an update of ECCE meets: a copy the user got long ago, both layers.
    for base, version in ((sb.user, '0.9'), (sb.system, own)):
        old = base / 'MOPAC'
        shutil.copytree(str(layer / 'MOPAC'), str(old))
        text = json.loads((old / 'manifest.json').read_text())
        (old / 'manifest.json').write_text(json.dumps(dict(text, version=version)))
    dirs = same_path('old copies of the user and the system')
    check(str(layer / 'MOPAC/parsers') in dirs and not [d for d in dirs if d.startswith((str(sb.user), str(sb.system)))],
          'copies that are not newer are not used', dirs)
    rc, obj, out = run('list')
    check([p['layer'] for p in obj['packs'] if p['name'] == 'MOPAC' and p['in_use']] == ['ecce'],
          'list marks the one in use', out)
    (sb.system / 'MOPAC/manifest.json').write_text(json.dumps(dict(text, version='99.9')))
    check(str(sb.system / 'MOPAC/parsers') in same_path('a newer copy of the system'),
          'a newer system copy is used')

    shutil.rmtree(str(layer / 'MOPAC/parsers'))
    check(package_check.problems(home), 'the package check sees a missing file')
    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
