#!/usr/bin/env python3
"""The job script of a CP2K hybrid calculation: PBE first, then the input (#589).

    tests/parsers/gensub_cp2k_hybrid_test.py

The scripts gensub writes run under sh with a stand-in cp2k that writes the
file its input names: the default command, a stand-in mpirun, a user's own
command, a failed PBE run, a command that goes to the run directory, and a
job that is terminated during the PBE run.
"""
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DECK = '''@SET ECCE_PBE_START 0
@IF ( ${ECCE_PBE_START} == 1 )
FILENAME =cp2k-PBE.wfn
@ENDIF
'''
PROGRAM = '''#!/bin/sh
while [ $# -gt 1 ]; do [ "$1" = -i ] && deck=$2; shift; done
kind=hybrid
grep -q '^@SET ECCE_PBE_START 1' "$deck" && kind=pbe
echo "$kind" >> "$STUB_LOG"
if [ $kind = pbe ]; then
  if [ -n "$STUB_SLOW" ]; then exec sleep 60; fi
  if [ -n "$STUB_FAIL" ]; then echo "PBE stopped: reason"; exit 3; fi
  echo orbitals > cp2k-PBE.wfn
fi
echo "run $kind"
if [ -s cp2k-PBE.wfn ]; then echo "orbitals found"; fi
echo "PROGRAM ENDED AT"
exit ${STUB_EXIT:-0}
'''
failures = 0


def check(ok, what, detail=''):
    global failures
    print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        failures += 1
        print('      ' + str(detail).strip().replace('\n', '\n      ')[:1800])


def main():
    top = Path(tempfile.mkdtemp(prefix='gensub-hybrid-'))
    try:
        home = top / 'ecce'
        (home / 'scripts').mkdir(parents=True)
        for name in ('gensub', 'ecce_cshtosh.py'):
            shutil.copy2(str(REPO / 'scripts' / name), str(home / 'scripts'))
        shutil.copytree(str(REPO / 'scripts/parsers'), str(home / 'scripts/parsers'))
        (home / 'siteconfig').mkdir()
        (home / 'siteconfig/submit.site').write_text('')
        (home / 'siteconfig/Machines').write_text(
            'box\tbox\tGeneric\tLocal\tUnspecified\t64:1\tssh\t:CP2K\tWS\n')
        program = top / 'my codes' / 'cp2k.psmp'
        program.parent.mkdir()
        program.write_text(PROGRAM)
        program.chmod(0o755)
        bindir = top / 'bin'
        bindir.mkdir()
        (bindir / 'mpirun').write_text('#!/bin/sh\necho "ranks: $2"\nshift 2\nexec "$@"\n')
        (bindir / 'mpirun').chmod(0o755)
        user = top / 'home'
        (user / '.ECCE').mkdir(parents=True)

        def make(name, *options, **kw):
            run = top / ('run ' + name)
            run.mkdir()
            (run / 'w.cp2kin').write_text(kw.get('deck', DECK))
            (user / '.ECCE/CONFIG.box').write_text('CP2K: %s\n%s' % (program, kw.get('config', '')))
            env = dict(os.environ, ECCE_HOME=str(home), ECCE_REALUSERHOME=str(user), HOME=str(user),
                       PATH=str(bindir) + os.pathsep + os.environ['PATH'], STUB_LOG=str(run / 'order'),
                       **kw.get('env', {}))
            made = subprocess.run([sys.executable, str(home / 'scripts/gensub'), '-H', 'box', '-Q', 'Shell',
                                   '-c', 'CP2K', '-r', str(run), '-i', 'w.cp2kin', '-o', 'w.cp2kout',
                                   '-f', 'submit__w'] + list(options),
                                  cwd=str(run), env=env, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, universal_newlines=True)
            check(made.returncode == 0, '%s: gensub writes the script' % name, made.stdout)
            return run, env

        def result(run):
            order = (run / 'order').read_text().split() if (run / 'order').exists() else []
            out = (run / 'w.cp2kout').read_text() if (run / 'w.cp2kout').exists() else ''
            state = re.search(r'Final exit status = (\S+)', out)
            return order, out, state.group(1) if state else 'none'

        def script(name, *options, **kw):
            run, env = make(name, *options, **kw)
            subprocess.run(['sh', 'submit__w'], cwd=str(run), env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            return (run,) + result(run)

        def good(name, run, order, out, state):
            check(order == ['pbe', 'hybrid'] and 'orbitals found' in out and 'run pbe' not in out
                  and 'started from atoms' not in out and state == '0'
                  and 'run pbe' in (run / 'cp2k-pbe/w.cp2kout').read_text()
                  and (run / 'w.cp2kin').read_text() == DECK,
                  '%s: PBE in its folder, then the input as it was, with the orbitals' % name, out)

        good('one process', *script('one'))
        run, order, out, state = script('two', '-n', '2')
        good('mpirun', run, order, out, state)
        check('ranks: 2' in out, 'mpirun starts two processes', out)
        good('threads', *script('threads', '-n', '4', '-K', '2'))
        for number, text in enumerate(('"$cp2k" -i $inFile > $outFile 2>&1',
                                       'export A=1; mpirun -np $totalprocs "$cp2k" -i w.cp2kin | tee ${outFile} > /dev/null')):
            good(text, *script('own %d' % number, config='CP2KCommand { %s }\n' % text))

        run, order, out, state = script('fail', env={'STUB_FAIL': '1'})
        check(order == ['pbe', 'hybrid'] and state == '0' and 'started from atoms' in out
              and 'exit status 3' in out and 'PBE stopped: reason' in out,
              'a failed PBE run is reported with its last lines, and the calculation starts from atoms', out)
        run, order, out, state = script('exit', env={'STUB_EXIT': '7'})
        check(state == '7', "the exit status is the hybrid run's own", out)
        run, order, out, state = script('cd', config='CP2KCommand { cd "$runDir" && "$cp2k" -i $inFile > $outFile }\n')
        check(order == ['hybrid'] and state == '0' and 'names the run directory' in out,
              'a command that goes to the run directory: no PBE run, and the output says so', out)
        run, order, out, state = script('plain', deck='&GLOBAL\n&END GLOBAL\n')
        check(order == ['hybrid'] and state == '0' and 'PBE' not in out and not (run / 'cp2k-pbe').exists(),
              'an input without the switch runs once', out)

        run, env = make('stop', env={'STUB_SLOW': '1'})
        job = subprocess.Popen(['sh', 'submit__w'], cwd=str(run), env=env, start_new_session=True,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            if (run / 'order').exists():
                break
            time.sleep(0.1)
        time.sleep(0.3)
        os.killpg(job.pid, signal.SIGTERM)
        try:
            job.wait(timeout=20)
        except subprocess.TimeoutExpired:
            os.killpg(job.pid, signal.SIGKILL)
        order, out, state = result(run)
        status = (run / '.ecce.status').read_text().strip() if (run / '.ecce.status').exists() else 'none'
        check(order == ['pbe'] and status == '302',
              'Terminate during the PBE run: the calculation does not start', (order, status))

        # The scheduler's TERM may reach only the program.
        run, env = make('stop2', env={'STUB_SLOW': '1'})
        job = subprocess.Popen(['sh', 'submit__w'], cwd=str(run), env=env, start_new_session=True,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        pid = None
        for _ in range(100):
            for entry in Path('/proc').glob('[0-9]*'):
                try:
                    if (os.getpgid(int(entry.name)) == job.pid
                            and (entry / 'cmdline').read_bytes().startswith(b'sleep\0')):
                        pid = int(entry.name)
                except (OSError, ProcessLookupError):
                    pass
            if pid:
                break
            time.sleep(0.1)
        if pid:
            os.kill(pid, signal.SIGTERM)
            job.wait(timeout=20)
            check(result(run)[0] == ['pbe'], 'only the PBE program is stopped: the calculation does not start',
                  result(run)[0])
        else:
            os.killpg(job.pid, signal.SIGKILL)
            job.wait()
            print('ok    (no /proc: stopping only the program is not tested)')
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    print('%d failed' % failures if failures else 'all passed')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
