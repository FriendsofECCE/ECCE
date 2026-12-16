#!/usr/bin/env python3
"""ecce-pack CLI contract (#475): exit codes, refusals write nothing, remove
is scoped, paths names the layer.  No GUI, no build, no network.

Needs scripts/ecce-pack (stage 1a); until it exists every check fails.
"""
import hashlib
import json
import os
import shutil
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_fixture                                   # noqa: E402
from packs_lib import Sandbox, Checker, CLI, REPO     # noqa: E402

check = Checker()

BAD = [  # fixture -> expected exit code
    ('truncated', 4), ('no_manifest', 4), ('bad_manifest', 4), ('missing_file', 4),
    ('traversal', 4), ('absolute_path', 4), ('elf_binary', 4), ('bad_shebang', 4),
    ('script_outside_scripts', 4), ('binary_in_codereg', 4), ('wrong_sha', 3), ('newer_ecce', 5),
]


def main():
    if not os.path.exists(CLI):
        print('PENDING: %s does not exist yet' % CLI)
    sb = Sandbox()
    fixtures = make_fixture.build_all(sb.root / 'fx')

    # --- usage
    rc, obj, out = sb.run()
    check(rc == 1, 'no command is a usage error (1)', out)
    rc, obj, out = sb.run('frobnicate')
    check(rc == 1, 'unknown command is a usage error (1)', out)
    rc, obj, out = sb.run('install')
    check(rc == 1, 'install without an argument is a usage error (1)', out)

    # --- good install
    rc, obj, out = sb.run('install', str(fixtures['good']))
    check(rc == 0, 'good pack installs (0)', out)
    check(bool(obj) and obj.get('result') == 'ok' and obj.get('pack') == 'G09'
          and obj.get('version') == '1.0.0' and obj.get('location', '').startswith(str(sb.user)),
          'JSON names result, pack, version, location in the user folder', out)
    folder = sb.user / 'G09'
    want = make_fixture.collect('G09')
    got = {str(p.relative_to(folder)): p.read_bytes()
           for p in folder.rglob('*') if p.is_file() and p.name != 'manifest.json'}
    check(got == want, 'installed files are byte-identical to the tree files')
    check(not [p for p in sb.user.iterdir() if p.name != 'G09'], 'no temp folder left behind')
    modes = {rel: (folder / rel).stat().st_mode & 0o777 for rel in want}
    def expect_exec(r):     # an executable tree script stays one; an exec bit on data is dropped
        return bool(make_fixture.MODES.get(r, 0) & 0o111) and want[r].startswith(b'#!') \
            and r.startswith(('parsers/', 'codereg/'))
    check(all(bool(modes[r] & 0o111) == expect_exec(r) for r in want),
          'file modes: tree scripts stay executable, exec bits on data files are dropped')
    check(any(expect_exec(r) for r in want), 'the G09 pack has executable scripts to test that with')

    rc, obj, out = sb.run('verify', 'G09')
    check(rc == 0, 'verify of an intact pack (0)', out)
    rc, obj, out = sb.run('list')
    check(rc == 0 and obj and [p.get('name') for p in obj.get('packs', [])] == ['G09'],
          'list shows G09', out)
    check(obj and obj['packs'][0].get('version') == '1.0.0', 'list shows its version', out)

    # --- every bad fixture: its code, nothing written (into a clean sandbox)
    for kind, code in BAD:
        bad = Sandbox()
        rc, obj, out = bad.run('install', str(fixtures[kind]))
        check(rc == code, '%s refused with %d' % (kind, code), 'got %s: %s' % (rc, out))
        check(bad.tree() == [], '%s: nothing written' % kind, bad.tree())
        check(bool(obj) and obj.get('result') == 'error' and obj.get('message'),
              '%s: JSON error with a message' % kind, out)
        check(not (bad.root / 'escaped.txt').exists() and not (bad.user / 'escaped.txt').exists()
              and not Path('/tmp/ecce-pack-absolute.txt').exists(),
              '%s: nothing written outside the pack folder' % kind)
        shutil.rmtree(str(bad.root))

    # --- duplicate code, downgrade, upgrade (G09 1.0.0 is installed)
    before = sb.tree()
    rc, obj, out = sb.run('install', str(fixtures['duplicate_code']))
    check(rc == 7, 'a second pack with the same code is refused (7)', out)
    check(sb.tree() == before, 'duplicate code: nothing written', sb.tree())
    rc, obj, out = sb.run('install', str(fixtures['older']))
    check(rc == 7, 'downgrade is refused (7)', out)
    check(sb.tree() == before, 'downgrade: nothing written')
    rc, obj, out = sb.run('install', str(fixtures['newer']))
    check(rc == 0, 'newer version replaces the older (0)', out)
    rc, obj, out = sb.run('list')
    check(obj and [p.get('version') for p in obj.get('packs', [])] == ['1.1.0'], 'list shows 1.1.0', out)
    rc, obj, out = sb.run('install', str(fixtures['older']), '--allow-downgrade')
    check(rc == 0, 'downgrade with --allow-downgrade (0)', out)

    # --- verify notices damage
    victim = sb.user / 'G09' / 'parsers' / 'ai.gauss09'
    good_bytes = want['parsers/ai.gauss09']
    victim.parent.mkdir(parents=True, exist_ok=True)
    victim.write_bytes(good_bytes + b'#\n')
    rc, obj, out = sb.run('verify', 'G09')
    check(rc == 3, 'verify of a changed file (3)', out)
    victim.unlink() if victim.exists() else None
    rc, obj, out = sb.run('verify', 'G09')
    check(rc == 4, 'verify of a missing file (4)', out)
    victim.write_bytes(good_bytes)
    rc, obj, out = sb.run('verify', 'NoSuchPack')
    check(rc == 8, 'verify of a pack that is not installed (8)', out)

    # --- paths: layer of each file; user shadows system shadows built in
    rc, obj, out = sb.run('paths', '--code', 'Gaussian-09')
    files = {(f['part'], f['name']): f for f in (obj or {}).get('files', [])}
    check(rc == 0 and ('parsers', 'ai.gauss09') in files, 'paths lists the pack\'s parser', out)
    check(all(f['layer'] == 'user' and f['path'].startswith(str(sb.user)) for f in files.values()),
          'paths: every file of the user-installed pack comes from the user layer', out)
    check(all(f.get('pack') == 'G09' for f in files.values()), 'paths names the pack of each file', out)
    rc, obj, out = sb.run('paths', '--code', 'NoSuchCode')
    check(rc == 8, 'paths for a code no pack provides (8)', out)

    # --- system install: root-free here because ECCE_PACK_DIRS points at a temp folder
    sb2 = Sandbox()
    rc, obj, out = sb2.run('install', '--system', str(fixtures['good']))
    check(rc == 0 and (sb2.system / 'G09' / 'manifest.json').exists(), 'install --system goes to the system folder', out)
    rc, obj, out = sb2.run('paths', '--code', 'Gaussian-09')
    check(obj and obj.get('files') and all(f['layer'] == 'system' for f in obj['files']),
          'paths: system layer reported', out)
    rc, obj, out = sb2.run('install', str(fixtures['newer']))
    rc, obj, out = sb2.run('paths', '--code', 'Gaussian-09')
    check(obj and obj.get('files') and all(f['layer'] == 'user' for f in obj['files']),
          'precedence: user shadows system', out)
    shutil.rmtree(str(sb2.user / 'G09'), ignore_errors=True)
    rc, obj, out = sb2.run('paths', '--code', 'Gaussian-09')
    check(obj and obj.get('files') and all(f['layer'] == 'system' for f in obj['files']),
          'precedence: system again when the user copy is gone', out)
    shutil.rmtree(str(sb2.root))

    # --- remove only deletes that pack's folder
    other = make_fixture.write_zip(
        sb.root / 'other.zip', {'cap/Other.edml': b'<x/>\n'},
        {'format': 1, 'name': 'Other', 'version': '1.0.0', 'min_ecce': '9.7.0', 'codes': ['Other-Code'],
         'files': [{'path': 'cap/Other.edml', 'sha256': hashlib.sha256(b'<x/>\n').hexdigest()}]})
    rc, obj, out = sb.run('install', str(other))
    check(rc == 0, 'a second, unrelated pack installs (0)', out)
    (sb.user / 'notes.txt').write_text('mine\n')
    sys_pack = sb.system / 'Keep'
    sys_pack.mkdir()
    (sys_pack / 'x').write_text('x\n')
    rc, obj, out = sb.run('remove', 'G09')
    check(rc == 0, 'remove G09 (0)', out)
    check(not (sb.user / 'G09').exists(), 'G09 folder is gone')
    check((sb.user / 'Other' / 'cap' / 'Other.edml').exists() and (sb.user / 'notes.txt').exists()
          and (sys_pack / 'x').exists(), 'remove touched nothing but G09\'s folder')
    rc, obj, out = sb.run('remove', 'G09')
    check(rc == 8, 'remove of a pack that is not installed (8)', out)
    rc, obj, out = sb.run('paths', '--code', 'Gaussian-09')
    check(rc == 8, 'after remove no pack provides Gaussian-09 (8)', out)

    # --- permission
    if os.geteuid() != 0:
        ro = Sandbox()
        os.chmod(str(ro.user), 0o555)
        rc, obj, out = ro.run('install', str(fixtures['good']))
        check(rc == 6, 'unwritable pack folder (6)', out)
        os.chmod(str(ro.user), 0o755)
        shutil.rmtree(str(ro.root))
    else:
        print('skip  permission check: running as root')

    # --- index: local file, wrong checksum, unknown name, no network
    idx = Sandbox()
    zbytes = fixtures['good'].read_bytes()
    index = {'packs': [{'name': 'G09', 'version': '1.0.0', 'min_ecce': '9.7.0', 'size': len(zbytes),
                        'sha256': hashlib.sha256(zbytes).hexdigest(), 'url': str(fixtures['good'])}]}
    index_path = idx.root / 'packs-index.json'
    index_path.write_text(json.dumps(index))
    rc, obj, out = idx.run('install', 'G09', ECCE_PACK_INDEX=str(index_path))
    check(rc == 0 and (idx.user / 'G09').is_dir(), 'install NAME from a local index (0)', out)
    rc, obj, out = idx.run('install', 'Nope', ECCE_PACK_INDEX=str(index_path))
    check(rc == 2, 'a name the index does not list (2)', out)
    index['packs'][0]['sha256'] = '0' * 64
    index_path.write_text(json.dumps(index))
    idx2 = Sandbox()
    rc, obj, out = idx2.run('install', 'G09', ECCE_PACK_INDEX=str(index_path))
    check(rc == 3, 'zip does not match the index SHA-256 (3)', out)
    check(idx2.tree() == [], 'index checksum failure: nothing written', idx2.tree())
    rc, obj, out = idx2.run('install', 'G09', ECCE_PACK_INDEX='https://example.invalid/packs-index.json')
    check(rc == 2, 'ECCE_PACK_NO_NETWORK makes a URL index an error (2)', out)
    index['packs'][0]['version'] = '1.2.0'
    index['packs'][0]['sha256'] = hashlib.sha256(zbytes).hexdigest()
    index_path.write_text(json.dumps(index))
    rc, obj, out = idx.run('update', 'G09', ECCE_PACK_INDEX=str(index_path))
    check(rc in (0, 7), 'update G09 from the index answers 0 (or 7 when the zip is not newer)', out)
    rc, obj, out = idx2.run('update', 'G09', ECCE_PACK_INDEX=str(index_path))
    check(rc == 8, 'update of a pack that is not installed (8)', out)

    # --- the log
    log = idx.home / '.ECCE' / 'logs' / 'packs.log'
    check(log.exists() and 'unpack' in log.read_text(), '~/.ECCE/logs/packs.log records the steps')

    shutil.rmtree(str(sb.root))
    return check.finish('needs scripts/ecce-pack, #475 stage 1a')


if __name__ == '__main__':
    sys.exit(main())
