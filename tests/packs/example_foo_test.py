#!/usr/bin/env python3
"""The example pack of docs/adding-a-code.md: built from its own folder alone,
installed, its input generated, its job script made by gensub and run with a
stand-in program, the output parsed and imported.  The page's file list is
compared with the folder.
"""
import os
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from packs_lib import Sandbox, Checker, REPO         # noqa: E402

FOO = REPO / 'tests/packs/example-foo'
check = Checker()


def main():
    sb = Sandbox()
    work = sb.root / 'work'
    work.mkdir()
    parsers = sb.user / 'Foo/parsers'
    env = sb.env(PYTHONPATH=str(REPO / 'scripts/parsers'))

    def run(*args, **kw):
        done = subprocess.run([str(a) for a in args], cwd=str(work), stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, universal_newlines=True, timeout=120,
                              **dict({'env': env}, **kw))
        return done.returncode, done.stdout

    page = (REPO / 'docs/adding-a-code.md').read_text()
    # A row that starts "optional:" describes a file the example does not ship.
    # A name with (...) is a function of an analysis module.
    listed = set(re.findall(r'^\| `([^`(]+)` \| (?!optional:)', page, re.M))
    have = {str(p.relative_to(FOO)) for p in FOO.rglob('*') if p.is_file() and '__pycache__' not in p.parts}
    check(listed == have - {'foo'}, 'the page lists the files of the example', listed ^ (have - {'foo'}))

    # A copy outside the tree: nothing of the pack may come from ECCE's folders.
    shutil.copytree(str(FOO), str(sb.root / 'mine'))
    rc, out = run(sys.executable, REPO / 'tools/packs/build_pack.py', sb.root / 'mine/pack.txt', sb.root / 'zip')
    built = sb.root / 'zip/Foo-1.0.0.zip'
    if not check(rc == 0 and built.exists(), 'the pack builds from its own folder', out):
        return check.finish()
    with zipfile.ZipFile(str(built)) as z:
        names = set(z.namelist())
    want = {n for n in have if '/' in n} | {'manifest.json', 'config/Foo.xml'}
    check(names == want, 'the zip holds the files of the folder', names ^ want)
    rc, obj, out = sb.run('install', str(built))
    check(rc == 0, 'it installs', out)

    # A dialog named in the .edml without its .dlg would open as nothing (#1571).
    shutil.copytree(str(FOO), str(sb.root / 'nodlg'))
    edml = next((sb.root / 'nodlg/cap').glob('*.edml'))
    edml.write_text(edml.read_text().replace('theorydialog="footheory.dlg"', 'theorydialog="foobar.py"'))
    rc, out = run(sys.executable, REPO / 'tools/packs/build_pack.py', sb.root / 'nodlg/pack.txt', sb.root / 'zip2')
    check(rc != 0 and 'has no codereg/foobar.dlg' in out and not (sb.root / 'zip2/Foo-1.0.0.zip').exists(),
          'a pack without the .dlg of its dialog is refused', out[-300:])

    (work / 'foo.param').write_text('title: water\nCharge: 0\nTheory: Foo\nRunType: Energy\n'
                                    'ES.Theory.SCF.Accuracy: 1e-8\n')
    (work / 'foo.frag').write_text('title: water\nnum_atoms: 3\natom_info: symbol cart\natom_list:\n'
                                   'O 0.0 0.0 0.1\nH 0.0 0.7 -0.4\nH 0.0 -0.7 -0.4\n')
    shutil.copy2(str(parsers / 'foo.tpl'), str(work / 'foo.fooin'))
    rc, out = run(sys.executable, parsers / 'ai.foo', '-p', '-f', '-n', 'foo', '-t', 'foo.fooin')
    deck = (work / 'foo.fooin').read_text()
    check(rc == 0 and deck == 'charge 0\naccuracy 1e-8\nO 0.0 0.0 0.1\nH 0.0 0.7 -0.4\nH 0.0 -0.7 -0.4\n',
          'ai.foo writes the input, with the setting', out + deck)

    # gensub reads the machine list of its ECCE_HOME, so it gets a small one.
    home = sb.root / 'ecce'
    (home / 'siteconfig').mkdir(parents=True)
    shutil.copytree(str(REPO / 'scripts'), str(home / 'scripts'))
    (home / 'siteconfig/submit.site').write_text('')
    (home / 'siteconfig/Machines').write_text('box\tbox\tGeneric\tLocal\tUnspecified\t64:1\tssh\t:Foo\tWS\n')
    (sb.home / '.ECCE').mkdir(exist_ok=True)
    (sb.home / '.ECCE/CONFIG.box').write_text('Foo: %s\n' % (FOO / 'foo'))
    genv = dict(env, ECCE_HOME=str(home))
    rc, out = run(sys.executable, home / 'scripts/gensub', '-H', 'box', '-Q', 'Shell', '-c', 'Foo', '-r', work,
                  '-i', 'foo.fooin', '-o', 'foo.fooout', '-f', 'submit__foo', env=genv)
    check(rc == 0 and (work / 'submit__foo').exists(), 'gensub writes the job script', out)
    rc, out = run('sh', 'submit__foo', env=genv)
    result = work / 'foo.fooout'
    check(result.exists() and 'ends normally' in result.read_text(), 'the job script runs the program', out)

    desc = dict(re.findall(r'^(\w+)=(.*)', (parsers / 'foo.desc').read_text(), re.M))
    lines = [l for l in result.read_text().splitlines(True) if re.search(desc['Begin'], l)]
    done = run(sys.executable, parsers / desc['Script'], input=''.join(lines[-1:]))
    check(done == (0, 'key: TE\nsize:\n1\nvalues:\n-5.070544\nunits:\nHartree\nEND\n'),
          'foo.desc finds the energy and foo.energy gives it', done)

    shutil.copy2(str(result), str(work / 'old.fooout'))
    rc, out = run(sys.executable, parsers / 'foo.expt', 'old.fooout')
    check(rc == 0 and 'ES.Theory.SCF.Accuracy:\t1e-8\n' in (work / 'old.param').read_text() and
          'EditorFields:\tES.Theory.SCF.Accuracy=float\n' in (work / 'old.param').read_text() and
          'num_atoms:\t3\n' in (work / 'old.frag').read_text(), 'foo.expt imports the output', out)

    rc, obj, out = sb.run('remove', 'Foo')
    check(rc == 0 and sb.tree() == [], 'removed, nothing is left', out)
    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
