"""Shared helpers for the code-pack tests (#475): run ecce-pack in isolation."""
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(HERE))

CLI = os.environ.get('ECCE_PACK_CLI') or str(REPO / 'scripts' / 'ecce-pack')


class Sandbox:
    """A user folder, a system folder and a HOME, none of them the real ones."""

    def __init__(self):
        self.root = Path(tempfile.mkdtemp(prefix='ecce-packs-'))
        self.user = self.root / 'user'
        self.system = self.root / 'system'
        self.home = self.root / 'home'
        for d in (self.user, self.system, self.home):
            d.mkdir()

    def env(self, **extra):
        env = {k: v for k, v in os.environ.items()
               if not k.startswith('ECCE_PACK') and k != 'ECCE_HOME'}
        env.update(HOME=str(self.home), ECCE_REALUSERHOME=str(self.home),
                   ECCE_HOME=str(REPO), ECCE_PACK_NO_NETWORK='1',
                   ECCE_PACK_DIRS=str(self.user) + os.pathsep + str(self.system))
        env.update(extra)
        return env

    def run(self, *args, **extra):
        """(exit code, parsed JSON or None, stdout) of `ecce-pack --json ARGS`."""
        if not os.path.exists(CLI):
            return 127, None, 'no ecce-pack at ' + CLI
        proc = subprocess.run([sys.executable, CLI] + list(args) + ['--json'],
                              env=self.env(**extra), stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, universal_newlines=True, timeout=120)
        try:
            obj = json.loads(proc.stdout)
        except ValueError:
            obj = None
        return proc.returncode, obj, proc.stdout + proc.stderr

    def tree(self, root=None):
        """Every path under a folder (default: user + system), relative, sorted."""
        out = []
        for base in ([root] if root else [self.user, self.system]):
            out += [str(p.relative_to(self.root)) for p in sorted(Path(base).rglob('*'))]
        return out


class Checker:
    def __init__(self):
        self.failed = []

    def __call__(self, ok, what, detail=''):
        print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
        if not ok:
            self.failed.append(what)
            if detail:
                print('      ' + str(detail).strip().replace('\n', '\n      ')[:1200])
        return ok

    def finish(self, pending=None):
        if self.failed:
            if pending:
                print('\nPENDING (%s): %d check(s) failed' % (pending, len(self.failed)))
            print('\n%d FAILED: %s' % (len(self.failed), '; '.join(self.failed)))
            return 1
        print('\nall passed')
        return 0
