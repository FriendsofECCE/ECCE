#!/usr/bin/env python3
"""Example sets in a code pack (#475): build_pack.py takes and checks them,
ecce-pack installs, lists and removes them, both layers hold the same files.

PACK_DIRS (tests/packs/pack_dirs.C, optional) prints the C++ search folders of
the part, which must be those of scripts/ecce_codefiles.py.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from packs_lib import Sandbox, Checker, REPO     # noqa: E402
sys.path.insert(0, str(REPO / 'tools/packs'))
import build_pack     # noqa: E402

check = Checker()
SOURCE = REPO / 'data/client/examples/getting-started/xtb-water'
SPEC = 'pack Demo\nversion 1.0.0\nmin_ecce 9.7.0\ncodes Demo\nexamples demo-set\n'
SET = 'Demo Set\nWhat the set shows.\nwater|Water in a topic\n'


def make(root):
    """A pack source whose one set has a stored calculation in a topic."""
    folder = root / 'Demo'
    example = folder / 'examples/demo-set/water/demo-water'
    example.mkdir(parents=True)
    (folder / 'pack.txt').write_text(SPEC)
    (folder / 'examples/demo-set/set.txt').write_text(SET)
    # An extension no part of ECCE names: the stamp says which file it is.
    shutil.copy(str(SOURCE / 'water_xtb.out'), str(example / 'water_xtb.demoout'))
    shutil.copytree(str(SOURCE / 'stored'), str(example / 'stored'))
    return folder


def refused(root, change, words, what):
    folder = make(root)
    change(folder)
    try:
        build_pack.collect(build_pack.read_spec(folder / 'pack.txt'))
        check(False, what, 'accepted')
    except RuntimeError as err:
        check(words in str(err), what, str(err))
    shutil.rmtree(str(folder))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--program')
    args = ap.parse_args()
    sb = Sandbox()
    src = sb.root / 'src'
    topic = 'examples/demo-set/water/demo-water'

    # --- what build_pack.py refuses
    refused(src, lambda f: (f / 'examples/demo-set/set.txt').unlink(), 'needs a set.txt', 'a set without set.txt')
    refused(src, lambda f: (f / 'examples/demo-set/set.txt').write_text('General Chemistry\nText.\nwater|Water\n'),
            'already', 'a title ECCE has')
    refused(src, lambda f: (f / 'examples/demo-set/set.txt').write_text(SET + 'ice|Ice\n'),
            'not a folder', 'a topic without its folder')
    refused(src, lambda f: shutil.rmtree(str(f / topic / 'stored')), 'no stored calculation', 'an example not stored')
    refused(src, lambda f: (f / topic / 'water_xtb.demoout').write_text('other'), 'output of its stamp',
            'an output that is not the stored one')
    refused(src, lambda f: (f / topic / 'stored/water_xtb/notes').write_text('/home/someone/run'), 'path of the machine',
            'a home folder in the stored files')
    refused(src, lambda f: (f / topic / 'link').symlink_to(SOURCE / 'water.xyz'), 'is a link', 'a link')

    # --- the zip
    folder = make(src)
    spec = build_pack.read_spec(folder / 'pack.txt')
    zpath = build_pack.build(spec, sb.root / 'out')
    want = {p.relative_to(folder).as_posix(): p.read_bytes() for p in (folder / 'examples').rglob('*') if p.is_file()}
    with zipfile.ZipFile(str(zpath)) as z:
        got = {n: z.read(n) for n in z.namelist() if n != 'manifest.json'}
    check(got == want and any('.ecce-meta' in n for n in got), 'the zip holds the set whole, hidden files too')

    # --- install, list, paths, verify, remove
    rc, obj, out = sb.run('install', str(zpath))
    check(rc == 0, 'the pack installs', out)
    mine = sb.user / 'Demo'
    check(all((mine / n).read_bytes() == d for n, d in want.items()), 'installed files are the source files')
    rc, obj, out = sb.run('list')
    pack = next((p for p in obj['packs'] if p['name'] == 'Demo'), {})
    check(pack.get('examples') == [{'id': 'demo-set', 'title': 'Demo Set'}], 'list names the set', out)
    rc, obj, out = sb.run('paths', '--code', 'Demo')
    check(rc == 0 and {f['part'] + '/' + f['name'] for f in obj['files']} == set(want)
          and all(f['layer'] == 'user' for f in obj['files']), 'paths gives every file of the set', out)
    rc, obj, out = sb.run('verify', 'Demo')
    check(rc == 0, 'verify passes', out)
    code = ("import sys; sys.path.insert(0, %r); import ecce_codefiles as c; print('\\n'.join(c.part_dirs('examples')))"
            % str(REPO / 'scripts'))
    dirs = subprocess.check_output([sys.executable, '-c', code], env=sb.env(), universal_newlines=True).split('\n')[:-1]
    check(dirs[0] == str(mine / 'examples') and dirs[-1] == str(REPO / 'data/client/examples'),
          'the lookup has the pack and ends with ECCE\'s own sets', dirs)
    if args.program:
        cxx = subprocess.check_output([args.program, 'examples'], env=sb.env(), universal_newlines=True).split('\n')[:-1]
        check(cxx == dirs, 'C++ looks in the same folders', cxx)
    rc, obj, out = sb.run('remove', 'Demo')
    check(rc == 0 and not mine.exists(), 'remove takes the set away', out)

    # --- a zip with a folder that is no set
    files = {n: d for n, d in want.items() if not n.endswith('set.txt')}
    bad = build_pack.write_zip(sb.root / 'bad.zip', files, {}, build_pack.manifest(spec, files))
    rc, obj, out = sb.run('install', str(bad))
    check(rc == 4 and not mine.exists(), 'a set without set.txt is refused (4), nothing written', out)

    # --- the layer that comes with ECCE; an absolute name stands in for packs/<name>
    build_pack.preinstalled = lambda: [str(folder)]
    layer = build_pack.unpacked(sb.root / 'layer')[0]
    check(all((layer / n).read_bytes() == d for n, d in want.items())
          and {f['path'] for f in json.loads((layer / 'manifest.json').read_text())['files']} == set(want),
          'the preinstalled layer has the same files')

    shutil.rmtree(str(sb.root))
    return check.finish('')


if __name__ == '__main__':
    sys.exit(main())
