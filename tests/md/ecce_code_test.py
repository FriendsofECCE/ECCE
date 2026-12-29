#!/usr/bin/env python3
"""ECCE-MD as a code of ECCE (#1181): its files fit together, the job script runs
the bundled program, and an install has the whole pack or, with ECCE_OFFER_MD off, none.

    tests/md/ecce_code_test.py

With ECCE_TEST_HOME, an install, that has all of the files or none.
"""
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tests/lammps'))
from systems import Checker    # noqa: E402

check = Checker()
CONFIG = REPO / 'data/client/config'
FILES = (['data/client/cap/ECCE-MD.edml', 'data/client/pixmaps/calceccemd.xpm', 'scripts/parsers/ai.eccemd',
          'scripts/parsers/ECCE-MD.expt'] +
         ['scripts/parsers/eccemd' + x for x in ('.tpl', '.desc', '.launchpp', '.thermo', '.end', '.prodstart', '.geomtrace', '.livetrace', '.mdsystem', '_job.py', '_check.py',
                                                 '_molecules.py', '_beads.py')] +
         ['scripts/codereg/eccemd%s.%s' % (d, x) for d in ('theory', 'runtype') for x in ('py', 'dlg')])
PACK = 'data/client/packs/ECCE-MD'
PROGRAM = '''#!/bin/sh
echo "threads $OMP_NUM_THREADS, args $*"
cat "$1"
exit $(sed -n 's/^exit //p' "$1")
'''


def dialog_lines(path, params=None):
    """The .dlg's lines with its includes expanded, as DetailsRules.cpp
    reads them: if/else/endif on the include's attributes, %NAME% filled."""
    params, out, conds = params or {}, [], []
    for raw in path.read_text().splitlines():
        s = re.sub(r'#.*', '', re.sub(r'"[^"]*"', lambda m: m.group(0).replace('#', ' '), raw)).strip()
        m = re.match(r'if\s+(!?)\s*(\w+)(?:=(\S+))?$', s)
        if m:
            v = params.get(m.group(2), '')
            on = (v == m.group(3)) if m.group(3) is not None else v not in ('', '0')
            conds.append([on != bool(m.group(1))] * 2)
        elif s == 'else':
            conds[-1][0] = not conds[-1][1]
        elif s == 'endif':
            conds.pop()
        elif s and all(c[0] for c in conds):
            line = re.sub(r'%([A-Z][A-Z0-9_]*)%', lambda m: params[m.group(1)], raw)
            if line.split()[0] == 'include':
                given = dict(t.split('=', 1) for t in shlex.split(line)[1:] if '=' in t)
                out += dialog_lines(path.parent / given.pop('file'), given)
            else:
                out.append(line)
    return out


def files():
    check(all((REPO / f).is_file() for f in FILES), 'every file is there', [f for f in FILES if not (REPO / f).is_file()])
    for f in (REPO / 'scripts').glob('*/*eccemd*'):
        check(str(f.relative_to(REPO)) in FILES, f.name + ' is one this test knows',
              'add it to FILES, and see that packs/ECCE-MD/pack.txt matches it')
    edml = ET.parse(str(REPO / FILES[0])).getroot()
    named = [e.text for e in edml.find('IntegrationFiles')]
    check(all('scripts/parsers/' + n in FILES for n in named), 'the descriptor names files that exist', named)
    generator = (REPO / 'scripts/parsers/ai.eccemd').read_text()
    summary = {i.get('key') for i in edml.iter('item')}
    offered = set()
    for part in ('theory', 'runtype'):
        text = '\n'.join(dialog_lines(REPO / ('scripts/codereg/eccemd%s.dlg' % part)))
        keys = re.findall(r'^\w+ name=(\S+)', text, re.M)
        offered |= set(keys)
        check(sorted(set(keys)) == sorted(set(re.findall(r'name="(ES\.\S+)"', (REPO / ('scripts/codereg/eccemd%s.py' % part)).read_text()))),
              'both %s dialogs have the same settings' % part, keys)
    read = set(re.findall(r"'(ES\.\w+\.ECCEMD\.\w+)'", generator))
    # Those of the stages are read in md_stages.py; it has some ECCE-MD refuses.
    refused = re.search(r"for name in \(('StageHeating'.*?)\):", generator).group(1)
    stages = set(re.findall(r"prefix \+ '(\w+)'", (REPO / 'scripts/parsers/md_stages.py').read_text()))
    stages -= set(re.findall(r'\w+', refused)) | {'HeatingSteps', 'HeatingFrom', 'FinalTemperature'}
    read |= {'ES.Runtype.ECCEMD.' + name for name in stages}
    check(offered == read, 'the generator reads every setting and no other', sorted(offered ^ read))
    check(summary <= offered, 'the summary shows settings that exist', sorted(summary - offered))


def hidden():
    block = ET.parse(str(REPO / 'packs/ECCE-MD/resource.xml')).getroot().find('ResourceType')
    check(block.get('applicationType') == 'ECCE-MD' and block.findtext('DescriptorFile') == 'ECCE-MD.edml' and
          block.findtext('MenuItem') and block.find('Icons').findtext('Normal') == 'calceccemd.xpm',
          'the menu entry fits the files')
    for name in ('ResourceDescriptor.xml', 'ResourceDescriptorRxn.xml'):
        check('ECCE-MD' not in (CONFIG / name).read_text(encoding='latin-1'), name + ' leaves ECCE-MD to its pack')
    inst = os.environ.get('ECCE_TEST_HOME')
    if not inst:
        print('note  no install to look at (ECCE_TEST_HOME)')
        return
    offered = os.path.exists(os.path.join(inst, PACK))
    check(not any(os.path.exists(os.path.join(inst, f)) for f in FILES), 'no file of it is outside the pack')
    # cap/, parsers/ ... of a pack are the last two parts of the path in the tree.
    there = [f for f in FILES if os.path.exists(os.path.join(inst, PACK, *f.split('/')[-2:]))]
    check(there == (FILES if offered else []), 'the install has %s of the files' % ('all' if offered else 'none'), there)


def job(top):
    """The job script, with a stand-in for the program in ECCE's bin."""
    home = top / 'ecce'
    for folder in ('scripts', 'siteconfig', 'bin'):
        (home / folder).mkdir(parents=True)
    for name in ('gensub', 'ecce_cshtosh.py'):
        shutil.copy2(str(REPO / 'scripts' / name), str(home / 'scripts'))
    shutil.copytree(str(REPO / 'scripts/parsers'), str(home / 'scripts/parsers'))
    (home / 'siteconfig/submit.site').write_text('')
    (home / 'siteconfig/Machines').write_text('localhost\tlocalhost\tGeneric\tLocal\tUnspecified\t64:1\tssh\t:ORCA\tWS\n')
    (home / 'bin/ecce-md').write_text(PROGRAM)
    (home / 'bin/ecce-md').chmod(0o755)
    user = top / 'home'
    (user / '.ECCE').mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if k not in ('ECCE_ECCEMD', 'OMP_NUM_THREADS')}
    env.update(ECCE_HOME=str(home), ECCE_REALUSERHOME=str(user), HOME=str(user))
    for name, deck, state in (('good', 'exit 0\necce-md finished normally\n', '0'),
                              ('noend', 'exit 0\nstopped\n', '231'),
                              ('limit', 'exit 241\necce-md stopped without converging\n', '241')):
        run = top / name
        run.mkdir()
        (run / 'eccemd.mdin').write_text(deck)
        made = subprocess.run([sys.executable, str(home / 'scripts/gensub'), '-H', 'localhost', '-Q', 'Shell',
                               '-c', 'ECCE-MD', '-r', str(run), '-i', 'eccemd.mdin', '-o', 'eccemd.mdout',
                               '-f', 'submit__md', '-n', '2'],
                              cwd=str(run), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        if not check((run / 'submit__md').exists(), name + ': gensub writes the job script', made.stdout):
            continue
        done = subprocess.run(['sh', 'submit__md'], cwd=str(run), env=env, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, universal_newlines=True)
        out = (run / 'eccemd.mdout').read_text() if (run / 'eccemd.mdout').exists() else ''
        everything = out + done.stdout + ''.join(p.read_text() for p in run.glob('*log*') if p.is_file())
        found = re.search(r'Final exit status = (\S+)', everything)
        check('threads 2, args eccemd.mdin' in out and found and found.group(1) == state,
              '%s: the bundled program ran on 2 threads, state %s' % (name, state), everything)


def main():
    files()
    hidden()
    top = Path(tempfile.mkdtemp(prefix='eccemd-code-'))
    try:
        if os.name == 'posix':
            job(top)
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
