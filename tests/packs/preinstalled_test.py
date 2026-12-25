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
import re
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from packs_lib import Sandbox, Checker, REPO         # noqa: E402
sys.path.insert(0, str(REPO / 'tools' / 'packs'))
import build_pack                                    # noqa: E402
import package_check                                 # noqa: E402

check = Checker()


def named_files(sb, home, layer, names):
    """Every file a pack's .edml and .desc name is found with no copy in the
    install; its importer runs from there, and the checker has its words."""
    env = sb.env(ECCE_HOME=str(home))
    env['PYTHONPATH'] = str(REPO / 'scripts/parsers')
    code = ('import sys; sys.path.insert(0, %r); import ecce_codefiles as c\n'
            'for w in sys.argv[1:]: print(c.code_file(*w.split("/", 1)))' % str(REPO / 'scripts'))
    in_packs = {p.name for p in layer.glob('*/parsers/*')}
    for name in names:
        wanted = set()
        for edml in (layer / name / 'cap').glob('*.edml'):
            root = ET.parse(str(edml)).getroot()
            for tag in ('Template', 'InputGenerator', 'Importer', 'ParseSpecification',
                        'LaunchPreprocessor', 'RemoteCheck', 'RemoteCheckReader',
                        'TaskInputGenerator', 'BasisTranslationScript'):
                wanted |= {'parsers/' + e.text.strip() for e in root.iter(tag)}
            for editor in root.iter('Editor'):
                wanted |= {'codereg/' + editor.get(k) for k in ('theorydialog', 'runtypedialog')}
        for desc in (layer / name / 'parsers').glob('*.desc'):
            wanted |= {'parsers/' + s for s in re.findall(r'^Script *= *(\S+)', desc.read_text(encoding='latin-1'), re.M)}
        # A script of the install that a pack borrows (LAMMPS: gromacs.md) stays there.
        wanted = sorted(w for w in wanted if w.split('/')[1] in in_packs or
                        not (REPO / 'scripts' / w).exists() or w.startswith('codereg/'))
        found = subprocess.run([sys.executable, '-c', code] + wanted, env=env, stdout=subprocess.PIPE,
                               universal_newlines=True).stdout.split('\n')[:-1]
        bad = [w for w, p in zip(wanted, found) if not p.startswith(str(layer / name)) or not os.path.isfile(p)]
        plain = [p for p in found if '/parsers/' in p and not p.endswith(('.tpl', '.desc')) and not os.access(p, os.X_OK)]
        # A pack without a code of its own (MARTINI) has neither file.
        coded = any((layer / name / 'parsers').glob('*.desc'))
        check(len(found) == len(wanted) and (len(wanted) > 5 or not coded) and not bad, '%s: the %d files its .edml and .desc name are found' % (name, len(wanted)), bad)
        check(os.name == 'nt' or not plain, name + ': its scripts are executable', plain)

    for name, script, fixture in (('MOPAC', 'MOPAC.expt', 'mopac/ch4_opt.out'),
                                  ('G16', 'Gaussian-16.expt', 'gaussian-16/co_freq.log')):
        run_dir = sb.root / ('import-' + name)
        run_dir.mkdir()
        shutil.copy(str(REPO / 'tests/parsers/fixtures' / fixture), str(run_dir))
        proc = subprocess.run([sys.executable, str(layer / name / 'parsers' / script), os.path.basename(fixture)],
                              cwd=str(run_dir), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        check(proc.returncode == 0 and len(list(run_dir.iterdir())) > 1, name + ': its importer reads an output', proc.stdout)

    # The checker as installed: the word list is in the pack only.
    tools = home / 'scripts/parsers'
    tools.mkdir(parents=True)
    shutil.copy(str(REPO / 'scripts/ecce_codefiles.py'), str(home / 'scripts'))
    shutil.copy(str(REPO / 'scripts/parsers/verifyinput'), str(tools))
    deck = sb.root / 'deck.mop'
    deck.write_text('PM7 NOTAWORD\ntitle\n\nH 0 0 0\nH 0 0 0.74\n')
    out = subprocess.run([sys.executable, str(tools / 'verifyinput'), '-f', str(deck), '-c', 'MOPAC'], env=env,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True).stdout
    check('"NOTAWORD"' in out and '"PM7"' not in out, "the input check uses the pack's word list", out)
    # From a shell nothing puts the packs' own check modules on PYTHONPATH.
    (sb.root / 'Si.upf').write_text('<UPF version="2.0.1"><PP_HEADER functional="PBE"/></UPF>\n')
    pw, lmp = sb.root / 'pw.in', sb.root / 'lmp.in'
    pw.write_text("&SYSTEM\n nat=1\n pseudo_dir='.'\n/\nATOMIC_SPECIES\nSi 28.08 Si.upf\n")
    lmp.write_text('units real\n')
    bare = {k: v for k, v in env.items() if k != 'PYTHONPATH'}
    for path, code, want in ((pw, 'QuantumESPRESSO', 'generated with PBE'), (lmp, 'LAMMPS', 'no run or minimize')):
        out = subprocess.run([sys.executable, str(tools / 'verifyinput'), '-f', str(path), '-c', code], env=bare,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True).stdout
        check(want in out, 'the input check from a shell finds the modules of the %s pack' % code, out)
    shutil.rmtree(str(home / 'scripts'))


def imports_from_other_packs(names):
    """Modules a preinstalled pack's scripts import from the parsers or codereg of
    a pack that need not be there: what two codes share stays in the install."""
    owner = {}
    for path in sorted(REPO.glob('packs/*/pack.txt')):
        spec = build_pack.read_spec(path)
        for part, file in build_pack.tree_files(spec):
            if file.suffix == '.py':
                owner.setdefault(file.stem, set()).add(spec['pack'])
    found = []
    for name in names:
        for part, file in build_pack.tree_files(build_pack.read_spec(REPO / 'packs' / name / 'pack.txt')):
            if part.split('/')[0] not in ('parsers', 'codereg'):
                continue
            text = file.read_text(encoding='latin-1')
            if file.suffix != '.py' and not re.match('#!.*python', text):
                continue
            for module in re.findall(r'^\s*(?:from|import)\s+(\w+)', text, re.M):
                if module in owner and name not in owner[module]:
                    found.append('%s: %s imports %s of %s' % (name, file.name, module, sorted(owner[module])))
    return found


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
    foreign = imports_from_other_packs(names)
    check(not foreign, 'no script of a pack needs a module that only another pack has', foreign)
    # 9.7.0 lacks what these packs use (labels from <CodeEntry>, md_stages.py, ...).
    release = (REPO / 'data/client/config/Version').read_text().split()[0]
    old = [n for n in names if release != '9.7.0' and
           build_pack.read_spec(REPO / 'packs' / n / 'pack.txt')['min_ecce'] == '9.7.0']
    check(not old, 'no pack of a later ECCE claims to work with 9.7.0: raise min_ecce', old)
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
    named_files(sb, home, layer, names)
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
    # The server TUI offers codes by the same rule, without the user's own packs.
    (home / 'scripts').mkdir(exist_ok=True)
    if not (home / 'scripts/ecce_codefiles.py').exists():
        shutil.copy(str(REPO / 'scripts/ecce_codefiles.py'), str(home / 'scripts'))
    sys.path.insert(0, str(REPO / 'packaging/dataserver/tui'))
    from ecce_server_tui.codes import available_codes
    shutil.copytree(str(layer / 'ORCA'), str(sb.user / 'Mine'))
    (sb.user / 'Mine/cap/ORCA.edml').rename(sb.user / 'Mine/cap/Mine.edml')
    (sb.system / 'MOPAC/cap/MOPAC.edml').write_text('<EDML/>')
    was = os.environ.get('ECCE_PACK_DIRS')
    os.environ['ECCE_PACK_DIRS'] = os.pathsep.join((str(sb.user), str(sb.system)))
    codes = available_codes(home)
    check('MOPAC' in codes and 'ORCA' in codes and 'Mine' not in codes,
          'the server TUI reads the copy in use, not an old one of the system', codes)
    (sb.system / 'MOPAC/manifest.json').write_text(json.dumps(dict(text, version='99.9')))
    check('MOPAC' not in available_codes(home), 'and a newer one of the system')
    if was is None:
        del os.environ['ECCE_PACK_DIRS']
    else:
        os.environ['ECCE_PACK_DIRS'] = was
    shutil.rmtree(str(sb.user / 'Mine'))
    check(str(sb.system / 'MOPAC/parsers') in same_path('a newer copy of the system'),
          'a newer system copy is used')

    script = layer / 'MOPAC/parsers/new.py'
    script.write_text('def sums():\n    import numpy as np\n')
    check(package_check.numpy_use(home) == [script], 'the package check sees a script that needs numpy (#1167)',
          package_check.numpy_use(home))
    script.unlink()
    shutil.rmtree(str(layer / 'MOPAC/parsers'))
    check(package_check.problems(home), 'the package check sees a missing file')
    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
