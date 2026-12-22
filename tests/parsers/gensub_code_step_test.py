#!/usr/bin/env python3
"""A code gensub has no method for brings its job step as <code>_job.py (#1171).

    tests/parsers/gensub_code_step_test.py

A made-up code "Foo-MD" has its foomd_job.py on the parsers path. The scripts
gensub writes are run under sh with a stand-in program: one process, two
processes under a stand-in mpirun, a user's own command, a missing end line and
a "not converged" line. The program's path holds spaces, quotes and shell
commands, which must reach the shell as text only.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
STEP = '''
NORMAL_END = 'Total wall time:'
NOT_CONVERGED = ('step limit reached',)

def job(gensub):
    path = gensub.config[gensub.v['lccode']]
    text = gensub.pathVar('foomd', path, 'ECCE_FOOMD')
    cmd = gensub.userCmd('foo-mdcommand')
    if cmd:
        return text + cmd + '\\n'
    run = '"$foomd" -in @inFile@ > @outFile@ 2>&1\\n'
    if int(gensub.v['mpiRanks']) > 1:
        run = 'mpirun -np @mpiRanks@ ' + run
    return text + gensub.t(run)
'''
PROGRAM = '''#!/bin/sh
echo "args: $*"
cat "$2"
'''
failures = 0


def check(ok, what, detail=''):
    global failures
    print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        failures += 1
        print('      ' + str(detail).strip().replace('\n', '\n      ')[:1500])


def main():
    top = Path(tempfile.mkdtemp(prefix='gensub-step-'))
    try:
        home = top / 'ecce'
        (home / 'scripts').mkdir(parents=True)
        shutil.copy2(str(REPO / 'scripts/gensub'), str(home / 'scripts'))
        for name in ('ecce_cshtosh.py',):
            shutil.copy2(str(REPO / 'scripts' / name), str(home / 'scripts'))
        shutil.copytree(str(REPO / 'scripts/parsers'), str(home / 'scripts/parsers'))
        (home / 'siteconfig').mkdir()
        (home / 'siteconfig/submit.site').write_text('')
        (home / 'siteconfig/Machines').write_text(
            'box\tbox\tGeneric\tLocal\tUnspecified\t64:1\tssh\t:Foo-MD\tWS\n')
        odd = top / "a b;touch $HOME-pwned '`touch pwned2`' $(touch pwned3)"
        odd.mkdir()
        program = odd / 'foo & bar'
        program.write_text(PROGRAM)
        program.chmod(0o755)
        bindir = top / 'bin'
        bindir.mkdir()
        (bindir / 'mpirun').write_text('#!/bin/sh\necho "ranks: $2"\nshift 2\nexec "$@"\n')
        (bindir / 'mpirun').chmod(0o755)
        user = top / 'home'
        (user / '.ECCE').mkdir(parents=True)

        def script(name, deck, *options, **kw):
            run = top / name
            run.mkdir()
            (run / 'foo.in').write_text(deck)
            (user / '.ECCE/CONFIG.box').write_text('Foo-MD: %s\n%s' % (program, kw.get('config', '')))
            env = dict(os.environ, ECCE_HOME=str(home), ECCE_REALUSERHOME=str(user),
                       HOME=str(user), PATH=str(bindir) + os.pathsep + os.environ['PATH'])
            made = subprocess.run([sys.executable, str(home / 'scripts/gensub'), '-H', 'box', '-Q', 'Shell',
                                   '-c', 'Foo-MD', '-r', str(run), '-i', 'foo.in', '-o', 'foo.out',
                                   '-f', 'submit__foo'] + list(options),
                                  cwd=str(run), env=env, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, universal_newlines=True)
            if made.returncode or not (run / 'submit__foo').exists() or kw.get('only_make'):
                return made, '', ''
            done = subprocess.run(['sh', 'submit__foo'], cwd=str(run), env=env, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, universal_newlines=True)
            made.stdout += done.stdout
            out = (run / 'foo.out').read_text() if (run / 'foo.out').exists() else ''
            state = re.search(r'Final exit status = (\S+)', out)
            return made, out, state.group(1) if state else 'none'

        made, out, _ = script('none', 'x\n')
        check(made.returncode != 0 and 'Missing function foomd' in made.stdout,
              'without foomd_job.py gensub says the code has no job step', made.stdout)
        (home / 'scripts/parsers/foomd_job.py').write_text(STEP)
        made, out, state = script('one', 'Total wall time: 1\n')
        check('args: -in foo.in' in out and state == '0', 'one process: the program ran and ended well',
              made.stdout + out)
        made, out, state = script('two', 'Total wall time: 1\n', '-n', '2')
        check('ranks: 2' in out and 'args: -in foo.in' in out and state == '0', 'two processes run under mpirun',
              made.stdout + out)
        made, out, state = script('own', 'Total wall time: 1\n',
                                  config='Foo-MDCommand: echo own; "$foomd" x $inFile > $outFile\n')
        check('args: x foo.in' in out and state == '0', "the user's own command replaces it", made.stdout + out)
        made, out, state = script('noend', 'stopped\n')
        check(state == '231', 'no end line: not a normal end', out)
        made, out, state = script('limit', 'step limit reached\nTotal wall time: 1\n')
        check(state == '241', 'the not-converged line is found', out)
        found = [str(p.relative_to(top)) for p in top.rglob('*pwned*') if p != odd and odd not in p.parents]
        check(not found, 'nothing in the path was run by the shell', found)

        for bad in ('end"; touch pwned; echo "', '$(touch pwned)', '`touch pwned`', 'a\\nb'):
            (home / 'scripts/parsers/foomd_job.py').write_text(STEP.replace('Total wall time:', bad))
            shutil.rmtree(str(home / 'scripts/parsers/__pycache__'), ignore_errors=True)
            shutil.rmtree(str(top / 'bad'), ignore_errors=True)
            made, _, _ = script('bad', 'x\n', only_make=True)
            check(made.returncode != 0 and 'the shell would act on' in made.stdout,
                  'an end line with %r is refused' % bad, made.stdout)
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    print('%d failed' % failures if failures else 'all passed')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
