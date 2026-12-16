#!/usr/bin/env python3
"""Job-side lookup with a pack installed (#475): gensub and the Python helper
use the layered search path (user > system > install), the same order as
Ecce::codeFile in C++.

A pack holding parsers/xtb_parse.py (a marked copy of the install's) must be
the module gensub imports; with no pack gensub uses the install's; user beats
system.  The descriptor staging in Launch (C++) is covered by the same lookup
and by the ON build compiling it.
"""
import hashlib
import importlib.machinery
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_fixture                                    # noqa: E402
from packs_lib import Sandbox, Checker, REPO           # noqa: E402

check = Checker()
PARSERS = REPO / 'scripts' / 'parsers'


def make_pack(path, name, code, marker):
    src = (PARSERS / 'xtb_parse.py').read_bytes() + ('\nPACK_MARKER = %r\n' % marker).encode()
    files = {'parsers/xtb_parse.py': src}
    man = {'format': 1, 'name': name, 'version': '1.0.0', 'min_ecce': '9.7.0', 'codes': [code],
           'files': [{'path': p, 'sha256': hashlib.sha256(d).hexdigest()} for p, d in files.items()]}
    return make_fixture.write_zip(path, files, man)


def gensub_module(sb):
    """What the module xtb_parse is, as gensub imports it under sb's environment."""
    code = ('import importlib.machinery, sys; '
            'm = importlib.machinery.SourceFileLoader("gensub", %r).load_module(); '
            'import xtb_parse; print(getattr(xtb_parse, "PACK_MARKER", "install"), xtb_parse.__file__)'
            % str(REPO / 'scripts' / 'gensub'))
    proc = subprocess.run([sys.executable, '-c', code], env=sb.env(), stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, universal_newlines=True, timeout=60)
    return proc.stdout.strip()


def main():
    sb = Sandbox()
    check(gensub_module(sb).startswith('install '), 'no pack: gensub uses the install\'s parsers')

    sys_zip = make_pack(sb.root / 'sys.zip', 'TestSys', 'Test-Sys', 'system')
    user_zip = make_pack(sb.root / 'user.zip', 'TestUser', 'Test-User', 'user')
    rc, obj, out = sb.run('install', '--system', str(sys_zip))
    check(rc == 0, 'system pack installs', out)
    got = gensub_module(sb)
    check(got.startswith('system ') and str(sb.system) in got, 'system pack: gensub imports its xtb_parse', got)
    rc, obj, out = sb.run('install', str(user_zip))
    got = gensub_module(sb)
    check(got.startswith('user ') and str(sb.user) in got, 'user pack beats the system pack', got)
    sb.run('remove', 'TestUser')
    sb.run('remove', '--system', 'TestSys')
    check(gensub_module(sb).startswith('install '), 'after remove: the install\'s again')

    # the helper agrees with ecce-pack paths
    sys.path.insert(0, str(REPO / 'scripts'))
    rc, obj, out = sb.run('install', str(make_fixture.build_all(sb.root / 'fx')['good']))
    os.environ.update(ECCE_PACK_DIRS=str(sb.user) + os.pathsep + str(sb.system), ECCE_HOME=str(REPO))
    import ecce_codefiles
    rc, obj, out = sb.run('paths', '--code', 'Gaussian-09')
    want = {(f['part'], f['name']): f['path'] for f in (obj or {}).get('files', [])}
    check(bool(want) and all(ecce_codefiles.code_file(part, name) == path
                             for (part, name), path in want.items() if part != 'config'),
          'ecce_codefiles.code_file resolves every file as ecce-pack paths does', out)
    check(ecce_codefiles.code_file('cap', 'NoSuch.edml') == str(REPO / 'data/client/cap/NoSuch.edml'),
          'a file nobody has resolves to the install path')
    shutil.rmtree(str(sb.root))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
