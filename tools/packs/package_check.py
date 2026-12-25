#!/usr/bin/env python3
"""Does a finished package hold its code packs? (#475)

    package_check.py ECCE_HOME      an unpacked package, or an install

Every pack of packs/preinstalled.txt must be complete in data/client/packs, no
other pack there, no pack's file in the built-in folders as well, and every
pack needs its stand-in for old calculations. A new pack needs no change here.
wxPython and numpy must not be there: their files are unsigned (#1157, #1167).
The programs of ECCE-MD and ECCE-PW and the pseudopotentials must be there too.
"""
import hashlib
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_pack         # noqa: E402


def wxpython(home):
    """Files of wxPython in the package's own Python (macOS: beside ecce/)."""
    found = []
    for top in (home, home.parent / 'python'):
        for pattern in ('wx*.pyd', 'wx/_core*.so', 'wx/_core*.pyd', 'wxPython*'):
            found += top.rglob(pattern)
    return sorted(set(found))


def numpy_use(home):
    """numpy, atomipy (which needs it), and scripts that import them."""
    found = []
    for top in (home, home.parent / 'python'):
        for name in ('numpy', 'atomipy'):
            found += [p for p in top.rglob(name) if p.is_dir()]
    needs = re.compile(rb'^\s*(import|from)\s+(numpy|scipy|atomipy)\b', re.M)
    for top in (home / 'scripts', home / 'siteconfig', home / 'data/client/packs'):
        # ecce-mlp runs on the compute machine, in the potential's own Python
        found += [p for p in top.rglob('*') if p.is_file() and p.name != 'ecce-mlp'
                  and (p.suffix == '.py' or not p.suffix) and needs.search(p.read_bytes())]
    return sorted(set(found))


def problems(home):
    home = Path(home)
    layer = home / 'data/client/packs'
    names = build_pack.preinstalled()
    found = ['wxPython is in the package: %s' % p for p in wxpython(home)[:3]]
    found += ['numpy is needed or in the package: %s' % p for p in numpy_use(home)[:3]]
    for name in names:
        try:
            manifest = json.loads((layer / name / 'manifest.json').read_text(encoding='utf-8'))
        except (OSError, ValueError) as err:
            found.append('%s is not in the package: %s' % (name, err))
            continue
        for entry in manifest['files']:
            path = layer / name / entry['path']
            if not path.is_file():
                found.append('%s: no %s' % (name, entry['path']))
            elif hashlib.sha256(path.read_bytes()).hexdigest() != entry['sha256']:
                found.append('%s: %s was changed' % (name, entry['path']))
    if layer.is_dir():
        found += ['%s is not in packs/preinstalled.txt' % p.name for p in sorted(layer.iterdir())
                  if p.name not in names]
    for path in sorted((build_pack.REPO / 'packs').glob('*/pack.txt')):
        spec = build_pack.read_spec(path)
        for rel, _ in build_pack.tree_files(spec):
            part, name = rel.split('/', 1)
            if (home / build_pack.PARTS[part] / name).exists():
                found.append('%s: %s is built in too' % (spec['pack'], rel))
        for code in spec['codes']:
            if not (home / 'data/client/config/missing-packs' / (code + '.edml')).is_file():
                found.append('%s: no stand-in for %s' % (spec['pack'], code))
    return found


def built_in(home):
    """The programs of the two built-in codes that are packs, and what they read."""
    home = Path(home)
    found = ['no bin/%s' % name for name in ('ecce-md', 'ecce-pw')
             if not any((home / 'bin' / (name + end)).is_file() for end in ('', '.exe'))]
    source = build_pack.REPO / 'third_party/pseudodojo'
    return found + ['no data/client/pseudodojo/%s' % p.relative_to(source).as_posix()
                    for p in sorted(source.rglob('*')) if p.is_file() and
                    not (home / 'data/client/pseudodojo' / p.relative_to(source)).is_file()]


def main():
    if len(sys.argv) != 2:
        print(__doc__.strip())
        return 2
    found = problems(sys.argv[1]) + built_in(sys.argv[1])
    for line in found:
        print('FAIL  ' + line)
    if not found:
        print('ok    code packs in the package: ' + ', '.join(build_pack.preinstalled()))
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main())
