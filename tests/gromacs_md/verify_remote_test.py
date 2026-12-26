#!/usr/bin/env python3
"""Verify's check on a compute machine (#371) with a stand-in gmx: what the user
reads, and that no folder is left on either side."""
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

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
        there.mkdir()
        gmx = tmp / 'gmx'
        env = dict(os.environ, HOME=str(home), ECCE_HOME=str(REPO), ECCE_REALUSERHOME=str(home),
                   ECCE_SITECONFIG_DIRS='%s:%s' % (home / '.ECCE', tmp), TMPDIR=str(there))
        env.pop('ECCE_GROMACS', None)
        (tmp / 'Machines').write_text('testhost\ttesthost\tVENDOR\tMODEL\tCPU\n')
        for f in ('QueueManagers', 'Queues'):
            if (REPO / 'siteconfig' / f).exists():
                shutil.copy(str(REPO / 'siteconfig' / f), str(tmp))
        (tmp / 'CONFIG.testhost').write_text('GROMACS: %s\nsetup {\nexport SITE=ready\n}\n' % gmx)

        def verify(body, mode='', limit='30'):
            staged = tmp / 'staged'
            staged.mkdir()
            for f, text in {'gromacs.mdp': 'integrator = md\n', 'topol.top': TOP, 'conf.gro': GRO}.items():
                (staged / f).write_text(text)
            gmx.unlink() if gmx.exists() else None
            if body is not None:
                gmx.write_text('#!/bin/sh\n[ "$SITE" = ready ] || exit 9\necho ran > %s\n%s\n' % (tmp / 'ran', body))
                gmx.chmod(0o755)
            r = subprocess.run([sys.argv[1], str(staged), 'gromacs.mdp', str(REPO / 'scripts/parsers'),
                                str(REPO / 'scripts/gensub')] + ([mode] if mode else []),
                               env=dict(env, ECCE_REMOTE_CHECK_TIMEOUT=limit), stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, universal_newlines=True)
            left = [p.name for p in there.iterdir()] + (['staged'] if staged.exists() else [])
            check(not left, 'nothing is left', left)
            for p in there.iterdir():
                shutil.rmtree(str(p))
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
        check(not said.strip() and not (tmp / 'ran').exists(), 'cancelled during the copy', said)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
