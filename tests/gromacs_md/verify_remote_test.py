#!/usr/bin/env python3
"""Verify's check on a compute machine (#371) with a stand-in gmx: what the user
reads, and that no folder is left on either side."""
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time

REPO = pathlib.Path(__file__).resolve().parents[2]
GRO = 'x\n    1\n    1SOL     OW    1   0.100   0.100   0.100\n   4.0   4.0   4.0\n'
TOP = '[ system ]\nx\n[ molecules ]\nSOL 1\n'
failed = 0


def check(ok, what, detail=''):
    global failed
    print(('ok    ' if ok else 'FAIL  ') + what)
    if not ok:
        failed += 1
        print(detail)


def main():
    with tempfile.TemporaryDirectory(prefix='verifyremote.') as tmp:
        tmp = pathlib.Path(tmp).resolve()
        home, there = tmp / 'home', tmp / 'there it is'
        (home / '.ECCE').mkdir(parents=True)
        work = tmp / 'work'
        there.mkdir()
        work.mkdir()
        gmx = tmp / 'gmx'
        env = dict(os.environ, HOME=str(home), ECCE_HOME=str(REPO), ECCE_REALUSERHOME=str(home),
                   ECCE_SITECONFIG_DIRS='%s:%s' % (home / '.ECCE', tmp), TMPDIR=str(there))
        env.pop('ECCE_GROMACS', None)
        (tmp / 'Machines').write_text('testhost\ttesthost\tVENDOR\tMODEL\tCPU\n')
        for f in ('QueueManagers', 'Queues'):
            if (REPO / 'siteconfig' / f).exists():
                shutil.copy(str(REPO / 'siteconfig' / f), str(tmp))
        (tmp / 'CONFIG.testhost').write_text('GROMACS: %s\nsetup {\nexport SITE=ready\n}\n' % gmx)

        def verify(body, mode='', limit='30', more={}, folder='staged', keep=(),
                   tmpdir=str(there)):
            staged = tmp / folder
            staged.mkdir()
            for f, text in dict({'gromacs.mdp': 'integrator = md\n', 'topol.top': TOP, 'conf.gro': GRO},
                                **more).items():
                (staged / f).write_text(text)
            gmx.unlink() if gmx.exists() else None
            if body is not None:
                gmx.write_text('#!/bin/sh\n[ "$SITE" = ready ] || exit 9\necho ran > %s\n%s\n' % (tmp / 'ran', body))
                gmx.chmod(0o755)
            r = subprocess.run([sys.argv[1], str(staged), 'gromacs.mdp', str(REPO / 'scripts/parsers'),
                                str(REPO / 'scripts/gensub')] + ([mode] if mode else []),
                               env=dict(env, ECCE_REMOTE_CHECK_TIMEOUT=limit, TMPDIR=tmpdir),
                               cwd=str(work), stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, universal_newlines=True)
            if mode == 'gone':
                shutil.rmtree(str(staged))
                shutil.rmtree(str(staged) + '-work')
                return r.stdout
            left = sorted([p.name for p in there.iterdir()] + [p.name for p in work.iterdir()] +
                          [p.name for p in tmp.iterdir() if p.name.startswith('staged')])
            check(left == sorted(keep), 'nothing is left', left)
            return r.stdout

        said = verify('exit 0')
        check('grompp accepted the inputs on the compute machine' in said, 'an accepted input', said)
        said = verify("printf '\\nERROR 1 [file gromacs.mdp]:\\n  tau-t must be larger\\n\\nFatal error:\\n"
                      "There was 1 error in input file(s)\\n'; exit 1")
        check('tau-t must be larger' in said and 'ECCE-' not in said, 'an error of grompp', said)
        said = verify(None)
        check('was not found' in said and 'not checked on testhost' in said, 'no GROMACS there', said)
        said = verify('sleep 20', limit='1')
        check('took more than 1 s' in said, 'a check that hangs', said)
        said = verify('exit 0', 'nologin')
        check('Permission denied' in said and 'from Launch first' in said, 'no login', said)
        (tmp / 'ran').unlink()
        said = verify('exit 0', 'cancel')
        check(said.strip() == 'logged in' and not (tmp / 'ran').exists(), 'cancelled during the copy', said)

        said = verify('exit 0', 'stagecancel')
        check(not said.strip(), 'cancelled before the login, while the inputs are copied', said)
        said = verify('exit 0')
        check('logged in' in said and 'is gone' not in said, "the window's own files stay", said)

        # A name that is a wildcard pattern, and a file that this pattern means.
        said = verify("grep -q one 'posre[1].itp' && grep -q two posre1.itp || { ls; exit 1; }",
                      more={'posre[1].itp': '; one\n', 'posre1.itp': '; two\n', "it's *.itp": ';\n',
                            'topol.top': '#include "posre[1].itp"\n' + TOP})
        check('grompp accepted the inputs' in said, 'an include file posre[1].itp', said)
        said = verify('exit 0', folder='staged[1]')
        check('staged[1]' in said and 'not checked on testhost' in said, 'a folder with a wildcard', said)

        # A relative $TMPDIR there: no folder is made in it.
        for relative in ('.', 'C:/tmp'):
            said = verify('case $PWD in %s/*|/tmp/*) exit 0;; esac; exit 1' % home, tmpdir=relative)
            check('grompp accepted the inputs' in said, 'TMPDIR=' + relative, said)
        # The connection is lost during the copy: removed on a new login.
        said = verify('exit 0', 'drop')
        check('Connection reset' in said and 'could not be removed' not in said, 'a lost connection', said)
        # ECCE ends during the copy: the next check after a day removes the folder,
        # and nothing else with a name like it.
        verify('exit 0', 'gone')
        left = [p.name for p in there.iterdir()]
        check(len(left) == 1, 'a folder is left when ECCE ends', left)
        verify('exit 0', keep=left)
        others = ['ecce-verify-mine', 'ecce-verify-1-2x', 'ecce-verify-12', 'other-1-2']
        for n in others:
            (there / n).mkdir()
        (there / 'ecce-verify-7-7').symlink_to(work)
        (there / 'ecce-verify-8-8').write_text('a file')
        others += ['ecce-verify-7-7', 'ecce-verify-8-8']
        for n in left + others:
            os.utime(str(there / n), (time.time() - 90000,) * 2)
        verify('exit 0', keep=others)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
