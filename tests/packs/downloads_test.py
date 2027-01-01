#!/usr/bin/env python3
"""The packs to download (#475): the build's packs/downloads (ECCE_PACK_DOWNLOADS,
else built here) holds the zip of every pack not in packs/preinstalled.txt
and their packs-index.json, the files uploaded as release assets. Each of
those packs installs by name from that index (as a file:// URL) into a test
home and then provides its code; with ECCE_PACK_INDEX unset, ecce-pack asks
the release of its own version, or the latest release for a -dev build.
"""
import json
import os
import shutil
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from packs_lib import Sandbox, Checker, REPO         # noqa: E402
sys.path.insert(0, str(REPO / 'tools' / 'packs'))
import build_pack                                    # noqa: E402

check = Checker()
RELEASES = 'https://github.com/FriendsofECCE/ECCE/releases'


def main():
    sb = Sandbox()
    shipped = set(build_pack.preinstalled())
    specs = [build_pack.read_spec(p) for p in sorted(REPO.glob('packs/*/pack.txt'))]
    wanted = sorted(s['pack'] for s in specs if s['pack'] not in shipped and 'offer' not in s)
    built = os.environ.get('ECCE_PACK_DOWNLOADS')
    if built:
        folder = Path(built)
    else:
        packs = sb.root / 'packs'
        for spec in specs:
            if spec['pack'] not in shipped:
                build_pack.build(spec, packs)
        folder = sb.root / 'downloads'
        build_pack.downloads(packs, folder)
    index = folder / 'packs-index.json'
    check(index.is_file(), 'the downloads folder has packs-index.json', folder)
    if not index.is_file():
        return check.finish()
    entries = {e['name']: e for e in json.loads(index.read_text()).get('packs', [])}
    check(wanted, 'some pack does not come with ECCE', sorted(shipped))
    check(sorted(entries) == wanted,
          'the index lists exactly the packs that do not come with ECCE', sorted(entries))
    check(sorted(p.name for p in folder.glob('*.zip')) == sorted(e['url'] for e in entries.values()),
          'the folder holds exactly the zips the index names', sorted(os.listdir(str(folder))))

    url = index.resolve().as_uri()
    for name in wanted:
        spec = next(s for s in specs if s['pack'] == name)
        rc, obj, out = sb.run('install', name, ECCE_PACK_INDEX=url)
        check(rc == 0 and (sb.user / name / 'manifest.json').is_file(),
              '%s: install by name from the file:// index' % name, out)
        rc, obj, out = sb.run('verify', name)
        check(rc == 0, '%s: the installed files match its manifest' % name, out)
        for code in spec['codes']:
            rc, obj, out = sb.run('paths', '--code', code)
            files = {(f['part'], f['name']): f['layer'] for f in (obj or {}).get('files', [])}
            check(rc == 0 and files.get(('cap', code + '.edml')) == 'user' and
                  files.get(('config', name + '.xml')) == 'user',
                  '%s: its .edml and <ResourceType> come from the installed pack' % code, out)
    rc, obj, out = sb.run('list')
    listed = {p['name']: p for p in (obj or {}).get('packs', [])}
    check(all(listed.get(n, {}).get('in_use') for n in wanted), 'list: every one is in use', out)

    # No ECCE_PACK_INDEX: the release's index (the sandbox refuses the download
    # and names the URL). A -dev version has no release of its own.
    home = Path(tempfile.mkdtemp(prefix='ecce-version-'))
    (home / 'data' / 'client' / 'config').mkdir(parents=True)
    for version, want in (('9.8.0-dev', '/latest/download/'), ('9.8.0', '/download/v9.8.0/')):
        (home / 'data' / 'client' / 'config' / 'Version').write_text(version + '\n')
        rc, obj, out = sb.run('available', ECCE_HOME=str(home))
        check(rc == 2 and RELEASES + want + 'packs-index.json' in out,
              'unset index, version %s: %s' % (version, RELEASES + want + 'packs-index.json'), out)
    rc, obj, out = sb.run('available', ECCE_PACK_INDEX='')
    check(rc == 2 and 'empty' in out, 'an empty ECCE_PACK_INDEX means no index', out)

    shutil.rmtree(str(home))
    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
