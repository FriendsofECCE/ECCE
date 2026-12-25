#!/usr/bin/env python3
"""A job whose module is missing on its node stops at once and says so.

Generates job scripts with scripts/gensub and runs them under each sh here (dash,
bash, bash as sh) against stand-ins for Lmod and the Tcl modules, which fail with
and without an exit status.  A job that finds its program goes on as before.
"""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FAILURES = 0

# `module load NAME...`: "good/..." loads and puts bin/ on the PATH, "alias" loads
# good/1, "warn/..." loads with a note on stderr, "silent/..." fails without a word.
STUB = r'''module() {
  [ "$1" = load ] || [ "$1" = add ] || return 0
  shift; rc=0
  for m in "$@"; do
    case $m in
      good/*|warn/*|other/*) n=$m ;;
      good) n=good/1 ;;
      alias) n=good/1 ;;
      silent/*) continue ;;
      *) FAIL; rc=RC; continue ;;
    esac
    case $m in warn/*) echo "warn: $m is deprecated and will be removed" >&2 ;; esac
    LOADEDMODULES="${LOADEDMODULES:+$LOADEDMODULES:}$n"; export LOADEDMODULES
    case $m in other/*) ;; *) PATH="BIN:$PATH"; export PATH ;; esac
  done
  return $rc
}
'''
LMOD = r'''printf 'Lmod has detected the following error:  The following module(s) are unknown:\n"%s"\n\nPlease check the spelling or version number. Also try "module spider ..."\n' "$m" >&2'''
TCL = r'''echo "ModuleCmd_Load.c(213):ERROR:105: Unable to locate a modulefile for '$m'" >&2'''
KINDS = {'Lmod rc 1': (LMOD, 1), 'Lmod rc 0': (LMOD, 0), 'Tcl rc 1': (TCL, 1), 'Tcl rc 0': (TCL, 0)}


def check(ok, what):
    global FAILURES
    if not ok:
        FAILURES += 1
    print(('  ok   ' if ok else '  FAIL ') + what)


def write(path, text, mode=0o644):
    with open(path, 'w') as f:
        f.write(text)
    os.chmod(path, mode)


def read(path):
    if not os.path.exists(path):
        return ''
    with open(path, errors='replace') as f:
        return f.read()


class Bed:
    def __init__(self, tmp):
        self.tmp = tmp
        self.config = None
        self.home = os.path.join(tmp, 'home')
        self.bin = os.path.join(tmp, 'bin')
        self.run = os.path.join(tmp, 'run')
        for d in ('home/data', 'home/siteconfig', 'bin', 'run', 'user/.ECCE', 'init/init'):
            os.makedirs(os.path.join(tmp, d))
        os.symlink(os.path.join(REPO, 'scripts'), os.path.join(self.home, 'scripts'))
        os.symlink(os.path.join(REPO, 'data/client'), os.path.join(self.home, 'data/client'))
        for name in ('QueueManagers', 'submit.site'):
            shutil.copy(os.path.join(REPO, 'siteconfig', name), os.path.join(self.home, 'siteconfig'))
        write(os.path.join(self.home, 'siteconfig/Machines'),
              'testhost\ttesthost\tTest\tTest\tTest\t4:1\tssh\tMOPAC\n')
        # The program writes what the job script takes for a normal end.
        write(os.path.join(self.bin, 'fakemopac'),
              '#!/bin/sh\necho ran >> "%s/ran"\necho "JOB ENDED NORMALLY" > "${1%%.*}.out"\n' % self.run, 0o755)

    def script(self, config):
        if config == self.config:
            return os.path.join(self.run, 'submit__x')
        self.config = config
        out = os.path.join(self.run, 'submit__x')
        params = os.path.join(self.tmp, 'params')
        write(os.path.join(self.home, 'siteconfig/CONFIG.testhost'), config)
        write(params, ' -H testhost\n -Q Shell\n -c MOPAC\n -d localhost\n -n 1\n -N 1\n'
                      ' -r %s\n -i a.mop\n -o a.out\n -f %s\n' % (self.run, out))
        env = dict(os.environ, ECCE_HOME=self.home, ECCE_REALUSERHOME=os.path.join(self.tmp, 'user'))
        r = subprocess.run([sys.executable, os.path.join(REPO, 'scripts/gensub'), '-p', params],
                           env=env, cwd=self.tmp, capture_output=True, text=True)
        if r.returncode:
            raise RuntimeError(r.stdout + r.stderr)
        return out

    def job(self, shell, config, stub, loaded=''):
        """(stopped for a module, ran, .ecce.status, output, stderr)"""
        out = self.script(config)
        for name in os.listdir(self.run):
            if name != 'submit__x':
                os.remove(os.path.join(self.run, name))
        write(os.path.join(self.run, 'a.mop'), 'PM7\n\n\n')
        env = {k: v for k, v in os.environ.items()
               if not k.startswith(('LMOD', 'MODULE', 'BASH_FUNC', 'ECCE_')) and k not in ('LOADEDMODULES', 'BASH_ENV', 'ENV')}
        if stub is not None:
            write(os.path.join(self.tmp, 'init/init/sh'),
                  STUB.replace('FAIL', stub[0]).replace('RC', str(stub[1])).replace('BIN', self.bin))
            env['MODULESHOME'] = os.path.join(self.tmp, 'init')
        if loaded:
            env['LOADEDMODULES'] = loaded
            env['PATH'] = self.bin + ':' + env['PATH']
        r = subprocess.run(shell + [out], env=env, cwd=self.run, capture_output=True, text=True, timeout=60)
        text = read(os.path.join(self.run, 'a.out'))
        return ('the job stops here' in text, os.path.exists(os.path.join(self.run, 'ran')),
                read(os.path.join(self.run, '.ecce.status')).strip(), text, r.stderr)


def main():
    shells = {os.path.realpath(shutil.which(s)): [s] for s in ('bash', 'dash', 'sh') if shutil.which(s)}
    shells = list(shells.values())
    if shutil.which('bash'):
        shells.append(['bash', '--posix'])
    node = os.uname().nodename
    with tempfile.TemporaryDirectory(prefix='ecce-module-') as tmp:
        bed = Bed(tmp)
        full = os.path.join(bed.bin, 'fakemopac')
        bare = 'MOPAC: fakemopac\n'
        gone = 'MOPAC: /no/such/folder/fakemopac\n'
        runs = [(shell, stub, ' '.join(shell) + ', ' + kind + ': ')
                for shell in shells for kind, stub in KINDS.items()]
        # What must stop, and the module it must name.
        for what, config, missing in (
                ('missing module', bare + 'MOPACModules: nosuch/2.1\n', 'nosuch/2.1'),
                ('one of two missing', bare + 'MOPACModules: other/1 nosuch/2.1\n', 'nosuch/2.1'),
                ('a program path that is not there', gone + 'MOPACModules: nosuch/2.1\n', 'nosuch/2.1'),
                ('in the set-up lines', bare + 'setup {\necho hello\nmodule load nosuch/2.1\n}\n', 'nosuch/2.1'),
                ('module add in an if', bare + 'setup {\nif true; then module add nosuch/2.1; fi\n}\n', 'nosuch/2.1'),
                ('a silent failure', bare + 'MOPACModules: silent/1\n', 'silent/1')):
            for shell, stub, name in runs:
                stopped, ran, status, text, err = bed.job(shell, config, stub)
                line = 'ECCE: could not load on the node %s: module %s' % (node, missing)
                ok = (stopped and not ran and status == '251' and (line + '\n') in text and line in err
                      and not os.path.exists(os.path.join(bed.run, '.ecce-module.err'))
                      and not os.path.exists(os.path.join(bed.run, 'ecce.submit.log'))
                      and ('silent' in missing or "nosuch/2.1" in err.replace(line, '')))
                check(ok, name + what + ('' if ok else ' %r' % ((status, ran, text[-300:], err[-300:]),)))
        # What must go on.
        for what, config, loaded in (
                ('module loads', bare + 'MOPACModules: good/1\n', ''),
                ('default version', bare + 'MOPACModules: good\n', ''),
                ('loaded under another name', bare + 'MOPACModules: alias\n', ''),
                ('a harmless warning', bare + 'MOPACModules: warn/1\n', ''),
                ('already loaded', bare + 'MOPACModules: silent/1\n', 'silent/1'),
                ('full path, module missing', 'MOPAC: %s\nMOPACModules: nosuch/2.1\n' % full, ''),
                ('the set-up tries a second module', bare + 'setup {\nmodule load nosuch/2.1\nmodule load good/1\n}\n', ''),
                ('set-up puts the program on the PATH', bare + 'MOPACModules: nosuch/2.1\nsetup {\nPATH=%s:$PATH\n}\n' % bed.bin, ''),
                ('no module at all', 'MOPAC: %s\n' % full, '')):
            for shell, stub, name in runs:
                stopped, ran, status, text, err = bed.job(shell, config, stub, loaded)
                ok = not stopped and ran and status == '0'
                check(ok, name + what + ' goes on' + ('' if ok else ' %r' % ((status, ran, text[-300:], err[-300:]),)))
        for shell in shells:
            stopped, ran, status, text, err = bed.job(shell, 'MOPAC: %s\nMOPACModules: good/1\n' % full, None)
            check(not stopped and ran and status == '0', ' '.join(shell) + ', no module command: goes on')
        text = read(bed.script('MOPAC: %s\nsetup: echo hello\n' % full))
        check('ecce_module' not in text, 'a script without modules has none of this')
        text = read(bed.script(bare + 'setup {\ncat > run.sh <<END\nmodule load nosuch/2.1\nEND\n}\n'))
        check('ecce_module load' not in text, 'a module line written for another script is left alone')
        text = read(bed.script(bare + 'MOPACModules: good/1\nMOPACCommand {\nother-program < a.mop\n}\n'))
        check('ecce_module_check "' not in text, 'a command that runs something else is not judged')
    print('PASS' if not FAILURES else 'FAILED (%d)' % FAILURES)
    return 1 if FAILURES else 0


if __name__ == '__main__':
    sys.exit(main())
