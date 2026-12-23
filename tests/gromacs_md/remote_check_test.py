#!/usr/bin/env python3
"""The check of a GROMACS input on the compute machine (#371), without a build:
gensub writes ecce-check.sh, it runs with a stand-in gmx that accepts, warns,
fails, hangs or is missing, and gromacs.launchpp -r reads what it printed."""
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time

REPO = pathlib.Path(__file__).resolve().parents[2]
PARSERS = REPO / 'scripts/parsers'
WARNING = """
WARNING 1 [file topol.top, line 9]:
  %s

"""
GMX = """#!/bin/sh
[ -f topol.top ] && [ -f my.ff/forcefield.itp ] || { echo "Fatal error:"; echo staging; exit 1; }
[ "$SITE" = ready ] || { echo "Fatal error:"; echo "no environment"; exit 1; }
%s
"""
failed = 0


def check(ok, what, detail=''):
    global failed
    print(('ok    ' if ok else 'FAIL  ') + what)
    if not ok:
        failed += 1
        print(detail)


def run(cmd, **kw):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          universal_newlines=True, **kw)


def main():
    with tempfile.TemporaryDirectory(prefix='remotecheck.') as tmp:
        tmp = pathlib.Path(tmp).resolve()
        rundir, local, home = tmp / 'run dir', tmp / 'local', tmp / 'home'
        for d in (rundir, local, home / '.ECCE'):
            d.mkdir(parents=True)
        gmx = tmp / 'gmx'
        env = dict(os.environ, HOME=str(home), ECCE_HOME=str(REPO), ECCE_REALUSERHOME=str(home),
                   ECCE_SITECONFIG_DIRS=str(tmp))
        env.pop('ECCE_GROMACS', None)

        def attempt(body, queue='sh', limit='30', setup='export SITE=ready'):
            (tmp / 'CONFIG.testhost').write_text(
                'GROMACS: %s\nsetup {\n%s\n}\n' % (gmx, setup))
            gmx.unlink() if gmx.exists() else None
            if body is not None:
                gmx.write_text(GMX % body)
                gmx.chmod(0o755)
            for f in local.iterdir():
                f.unlink()
            r = run([sys.executable, str(REPO / 'scripts/gensub'), '-Q', queue, '-H', 'testhost',
                     '-c', 'GROMACS', '-r', str(rundir), '-i', 'gromacs.mdp', '-o', 'gromacs.gmxlog',
                     '-S', 'sys', '-C', 'calc', '-f', str(local / 'submit__a'),
                     '-k', str(PARSERS / 'gromacs.remotecheck')], env=env, cwd=str(tmp))
            if not (local / 'ecce-check.sh').exists():
                return None, r.stdout, 0
            for f in ('gromacs.mdp', 'topol.top', 'conf.gro', 'my.ff__SLASH__forcefield.itp.gmxff'):
                (rundir / f).write_text('x\n')
            shutil.copy(str(local / 'ecce-check.sh'), str(rundir))
            before = sorted(p.name for p in rundir.iterdir() if p.name != 'ecce-check.sh')
            start = time.time()
            r = run(['sh', './ecce-check.sh', limit], env=env, cwd=str(rundir))
            took = time.time() - start
            check(before == sorted(p.name for p in rundir.iterdir()),
                  '  the run directory is as it was sent', sorted(os.listdir(str(rundir))))
            out = r.stdout
            status = int(out.rsplit('ECCE-CHECK-END ', 1)[1])
            return status, out.split('ECCE-CHECK-BEGIN\n', 1)[1].rsplit('ECCE-CHECK-END', 1)[0], took

        def reader(status, out):
            (local / 'ecce-check.txt').write_text(
                '%d\n%s' % (status, out.split('ECCE-CHECK-READY\n', 1)[1]))
            return run([sys.executable, str(PARSERS / 'gromacs.launchpp'), '-r', 'ecce-check.txt'],
                       cwd=str(local)).stdout

        for queue in ('sh', 'Slurm', 'PBS'):
            status, out, _ = attempt('exit 0', queue)
            check(status == 0 and 'grompp accepted the inputs' in reader(status, out),
                  queue + ': accepted', out)

        status, out, _ = attempt('echo "Fatal error:"; echo "No such moleculetype SOL"; exit 1')
        said = reader(status, out) if status is not None else ''
        check(status == 1 and said.startswith('ECCE-LAUNCH-WARNING\n') and
              'No such moleculetype SOL' in said and 'grompp -f gromacs.mdp' in said,
              'an error is reported in the words of grompp', out + said)

        sys.path.insert(0, str(PARSERS))
        sys.dont_write_bytecode = True
        import grompp_warn
        kinds = {w['harmless'] for w in grompp_warn.parse(WARNING % 'Some unknown trouble.', False)}
        check(kinds == {False} or kinds == {0}, 'the stand-in warning is one that stops the job', kinds)
        status, out, _ = attempt("cat <<'X'\n" + WARNING % 'Some unknown trouble.' + 'X\nexit 0')
        said = reader(status, out)
        check(status == 0 and said.startswith('ECCE-LAUNCH-WARNING\n') and 'Some unknown trouble.' in said,
              'a warning the job stops at is reported', out + said)
        harmless = next((t for t in HARMLESS if all(
            w['harmless'] for w in grompp_warn.parse(WARNING % t, False)) and
            grompp_warn.parse(WARNING % t, False)), None)
        check(harmless is not None, 'a harmless warning is known')
        if harmless:
            status, out, _ = attempt("cat <<'X'\n" + WARNING % harmless + 'X\nexit 0')
            said = reader(status, out)
            check('ECCE-LAUNCH-WARNING' not in said and harmless[:30] in said,
                  'a warning that does not stop the job is shown', out + said)

        status, out, took = attempt('sleep 41.371 &\nsleep 41.371', limit='1')
        left = [p for p in pathlib.Path('/proc').glob('[0-9]*/cmdline')
                if b'41.371' in (p.read_bytes() if os.access(str(p), os.R_OK) else b'')] \
            if os.path.isdir('/proc/self') else []
        check(status == 124 and took < 10 and not left, 'a check that hangs is ended, with its children',
              (status, took, left))

        status, out, _ = attempt(None)
        check(status == 125 and 'ECCE-CHECK-READY' in out, 'no gmx on the machine: not checked', out)
        status, out, _ = attempt('exit 0', setup='exit 3')
        check('ECCE-CHECK-READY' not in out, 'a set-up that ends the script: not checked', out)
    print('%d failed' % failed if failed else 'all passed')
    return 1 if failed else 0


HARMLESS = [
    'atom name 3 in topol.top and conf.gro does not match (Na+ - NA)',
    '1 non-matching atom name\n  atom names from topol.top will be used',
    'You are generating velocities so I am assuming you are equilibrating a\n  system.',
]

if __name__ == '__main__':
    sys.exit(main())
