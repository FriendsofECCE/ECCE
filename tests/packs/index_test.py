#!/usr/bin/env python3
"""The pack index (#475): the build's packs folder (ECCE_PACK_BUILT, else
built here) carries packs-index.json listing every zip with its size and
SHA-256; `ecce-pack available` reads it and says per pack what installing
would do; `ecce-pack install NAME` takes the pack the index names.
"""
import hashlib
import json
import os
import shutil
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from packs_lib import Sandbox, Checker, REPO         # noqa: E402
sys.path.insert(0, str(REPO / 'tools' / 'packs'))
import build_pack                                    # noqa: E402

check = Checker()


def status(sb, index):
    rc, obj, out = sb.run('available', ECCE_PACK_INDEX=str(index))
    return rc, {p['name']: p for p in (obj or {}).get('packs', [])}, out


def main():
    sb = Sandbox()
    specs = [build_pack.read_spec(p) for p in sorted(REPO.glob('packs/*/pack.txt'))]
    # Packs behind a build switch are not in a build where it is off.
    hidden = {s['pack'] for s in specs if 'offer' in s}
    specs = [s for s in specs if 'offer' not in s]
    built = os.environ.get('ECCE_PACK_BUILT')
    if built:
        folder = Path(built)
    else:
        folder = sb.root / 'packs'
        for spec in specs:
            build_pack.build(spec, folder)
        build_pack.index(folder)
    index = folder / 'packs-index.json'
    obj = json.loads(index.read_text())
    entries = {e['name']: e for e in obj.get('packs', [])}
    check(sorted(set(entries) - hidden) == sorted(s['pack'] for s in specs),
          'the index lists every pack the tree defines', sorted(entries))
    for name, e in entries.items():
        data = (folder / e['url']).read_bytes()
        check(e['sha256'] == hashlib.sha256(data).hexdigest() and e['size'] == len(data),
              '%s: size and SHA-256 are the zip\'s' % name)

    rc, packs, out = status(sb, index)
    check(rc == 0 and all(p['status'] == 'not-installed' for p in packs.values()),
          'available: nothing installed yet', out)
    rc, obj2, out = sb.run('install', 'MOPAC', ECCE_PACK_INDEX=str(index))
    check(rc == 0 and (sb.user / 'MOPAC').is_dir(), 'install MOPAC by name from the index', out)
    rc, packs, out = status(sb, index)
    check(packs.get('MOPAC', {}).get('status') == 'installed' and
          packs['MOPAC'].get('installed') == entries['MOPAC']['version'],
          'available: MOPAC is installed, at the index\'s version', out)

    # A newer version in the index is an update; one for a newer ECCE is not offered.
    copy = sb.root / 'idx2'
    shutil.copytree(str(folder), str(copy))
    obj['packs'] = [dict(e, version='9.9.9') if e['name'] == 'MOPAC' else dict(e, min_ecce='99.0.0')
                    for e in obj['packs']]
    (copy / 'packs-index.json').write_text(json.dumps(obj))
    rc, packs, out = status(sb, copy / 'packs-index.json')
    check(packs.get('MOPAC', {}).get('status') == 'update', 'available: a newer version is an update', out)
    others = [p for n, p in packs.items() if n != 'MOPAC']
    check(others and all(p['status'] == 'needs-newer-ecce' for p in others),
          'available: a pack for a newer ECCE says so', out)

    rc, obj3, out = sb.run('available', ECCE_PACK_INDEX='https://example.invalid/packs-index.json')
    check(rc == 2, 'available with ECCE_PACK_NO_NETWORK and a URL index is 2', out)
    rc, obj3, out = sb.run('available', ECCE_PACK_INDEX='')
    check(rc == 2, 'available with no index is 2', out)

    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
