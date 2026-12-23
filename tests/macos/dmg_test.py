#!/usr/bin/env python3
"""tests/macos/dmg.sh, the setup of the macOS CI steps, with a stand-in hdiutil (#1336).

    tests/macos/dmg_test.py

Runs on any Unix. Every setup command that fails must end the step with a line
naming it; a volume that stays busy is retried and then forced; and no step of
the workflow calls hdiutil by itself, where "bash -e" would end it unexplained.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
HDIUTIL = r'''#!/bin/bash
echo "$*" >> "$FAKE/calls"
case $1 in
  attach) [ -n "$ATTACH_RC" ] && exit "$ATTACH_RC"
          [ -n "$NO_APP" ] || { mkdir -p "$4/ECCE.app"; echo app > "$4/ECCE.app/file"; } ;;
  detach) case "$*" in *-force*) exit "${FORCE_RC:-0}" ;; esac
          n=$(grep -c "^detach" "$FAKE/calls"); [ "$n" -gt "${BUSY:-0}" ] || exit 16 ;;
esac
'''
STEP = 'appdir=$("%s" copy dist)\necho "ran the app in $appdir"\ncat "$appdir/ECCE.app/file"\n' % (HERE / 'dmg.sh')
failures = 0


def check(ok, what, detail=''):
    global failures
    print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        failures += 1
        print('      ' + detail.strip().replace('\n', '\n      '))
    return ok


def step(top, script, dmgs=('ECCE-1.dmg',), **settings):
    """(status, output, hdiutil calls) of a workflow step, run as GitHub does."""
    work = Path(tempfile.mkdtemp(dir=str(top)))
    (work / 'bin').mkdir()
    (work / 'dist').mkdir()
    (work / 'tmp').mkdir()
    for name in dmgs:
        (work / 'dist' / name).write_text('dmg')
    (work / 'bin/hdiutil').write_text(HDIUTIL)
    (work / 'bin/hdiutil').chmod(0o755)
    env = dict(os.environ, FAKE=str(work), DMG_RETRY_WAIT='0', TMPDIR=str(work / 'tmp'),
               PATH=str(work / 'bin') + os.pathsep + os.environ['PATH'], **settings)
    done = subprocess.run(['bash', '-e', '-c', script], cwd=str(work), env=env, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, universal_newlines=True, timeout=60)
    calls = (work / 'calls').read_text().splitlines() if (work / 'calls').exists() else []
    return done.returncode, done.stdout, calls


def main():
    top = Path(tempfile.mkdtemp(prefix='dmg-test-'))
    try:
        rc, out, calls = step(top, STEP)
        check(rc == 0 and out.endswith('app\n') and len(calls) == 2, 'the app is copied out and the volume detached', out)
        rc, out, calls = step(top, STEP, BUSY='2')
        check(rc == 0 and len([c for c in calls if c.startswith('detach')]) == 3 and 'exited 16' in out and
              'ran the app' in out, 'a volume busy twice: the third detach works', out)
        rc, out, calls = step(top, STEP, BUSY='99')
        check(rc == 0 and '-force' in calls[-1] and 'ran the app' in out, 'a volume always busy is forced', out)
        for what, words, settings in (
                ('attach fails', 'hdiutil attach dist/ECCE-1.dmg exited 7', dict(ATTACH_RC='7')),
                ('no app in the dmg', 'copying ECCE.app out of dist/ECCE-1.dmg exited 1', dict(NO_APP='1')),
                ('the forced detach fails', 'hdiutil detach -force', dict(BUSY='99', FORCE_RC='16')),
                ('there is no dmg', 'expected one ECCE-*.dmg in dist, found:', dict(dmgs=())),
                ('there are two', 'found: ECCE-1.dmg ECCE-2.dmg', dict(dmgs=('ECCE-1.dmg', 'ECCE-2.dmg')))):
            rc, out, calls = step(top, STEP, **settings)
            check(rc != 0 and '::error::setup failed: ' in out and words in out and 'ran the app' not in out,
                  what + ': the step stops and says so', out)
        rc, out, calls = step(top, STEP, NO_APP='1')
        check(calls[-1].startswith('detach'), 'a failed copy leaves nothing mounted', str(calls))
        hide = 'mkdir build-cmake stage\n"%s" hide build-cmake stage\nls\n' % (HERE / 'dmg.sh')
        rc, out, _ = step(top, hide)
        check(rc == 0 and 'build-cmake.gone' in out and 'stage.gone' in out, 'the build folders are moved away', out)
        rc, out, _ = step(top, hide.replace('mkdir build-cmake stage', 'mkdir build-cmake'))
        check(rc != 0 and 'setup failed: mv stage stage.gone' in out, 'a folder that is not there is named', out)

        workflow = (REPO / '.github/workflows/build.yml').read_text()
        check('hdiutil' not in workflow and workflow.count('tests/macos/dmg.sh copy dist') >= 5,
              'every step of build.yml that needs the app takes it through dmg.sh')
        # GitHub's default shell is "bash -e" without pipefail; only a named
        # bash has it.  Without it "check | tee log || rc=$?" is always 0.
        steps = re.split(r'(?m)^      - ', workflow)
        blind = [step.split('\n')[0] for step in steps
                 if re.search(r'(?m)^ +(?!#).*\| tee\b|^ *\| tee\b', step) and
                 not re.search(r'(?m)^        shell: (bash|msys2)|set -\w*o pipefail', step)]
        check(not blind, 'no step loses an exit status in "| tee"', str(blind))
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    print('%d failed' % failures if failures else 'all passed')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
